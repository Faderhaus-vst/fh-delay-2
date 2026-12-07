#include "Delay2Dsp.h"

namespace
{
    // Notenwerte in Viertelnoten; T = Triole, . = punktiert
    struct Division { const char* name; double beats; };
    constexpr Division divisions[] = {
        { "choice.division.free", 0.0 }, { "1/64", 0.0625 },     { "1/32", 0.125 },      { "1/16T", 1.0 / 6.0 },
        { "1/16", 0.25 },       { "1/16.", 0.375 },     { "1/8T", 1.0 / 3.0 },  { "1/8", 0.5 },
        { "1/8.", 0.75 },       { "1/4T", 2.0 / 3.0 },  { "1/4", 1.0 },         { "1/4.", 1.5 },
        { "1/2T", 4.0 / 3.0 },  { "1/2", 2.0 },         { "1/2.", 3.0 },        { "1/1", 4.0 } };

    constexpr double pi = 3.141592653589793, twoPi = 2.0 * pi;

    // Butterworth 4. Ordnung als zwei Stufen 2. Ordnung
    constexpr double butterQ1 = 0.5411961, butterQ2 = 1.3065630, butterQ = 0.7071068;

    // Diffuse: Allpass-Längen in ms (rechts etwas länger -> breiter)
    constexpr double diffuseMs[4] = { 2.3, 4.1, 6.7, 9.9 };
    constexpr double diffuseRight = 1.13;

    /** Kubische Hermite-Interpolation; bei ganzzahliger Position exakt das Sample. */
    inline float readHermite (const std::vector<float>& b, int mask, double pos)
    {
        const double fl = std::floor (pos);
        const int i = (int) fl;
        const float f = (float) (pos - fl);
        const float xm1 = b[(size_t) ((i - 1) & mask)], x0 = b[(size_t) (i & mask)];
        const float x1 = b[(size_t) ((i + 1) & mask)], x2 = b[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }

    /** Sättigung im Feedback: bei 0 linear, darüber weich (tanh mit etwas Asymmetrie wie ein Band). */
    inline float saturate (float x, float drive)
    {
        if (drive <= 1.0e-4f)
            return x;
        const float g = 1.0f + 8.0f * drive, bias = 0.15f * drive;
        const float tb = std::tanh (bias);
        const float y = (std::tanh (g * x + bias) - tb) / (g * (1.0f - tb * tb));
        return x + drive * (y - x);
    }

    /** Sicherung gegen Aufschaukeln: bis 1 unverändert, darüber weich bis höchstens 2. */
    inline float safety (float x)
    {
        const float a = std::abs (x);
        return a <= 1.0f ? x : std::copysign (1.0f + std::tanh (a - 1.0f), x);
    }
}

juce::StringArray Delay2Dsp::divisionNames()
{
    juce::StringArray names;
    for (auto& d : divisions)
        names.add (d.name);
    return names;
}

double Delay2Dsp::divisionBeats (int index)
{
    return index > 0 && index < (int) std::size (divisions) ? divisions[index].beats : 0.0;
}

float Delay2Dsp::effectiveTimeMs (const Settings& s, int side)
{
    const int k = (s.link || side == 0) ? 0 : 1;
    const double beats = divisionBeats (s.division[k]);
    double ms = beats > 0.0 ? beats * 60000.0 / juce::jlimit (20.0, 999.0, s.bpm) : (double) s.timeMs[k];
    if (side == 1)
        ms += juce::jlimit (-maxOffsetMs, maxOffsetMs, s.offsetMs);
    return (float) juce::jlimit ((double) minDelayMs, (double) maxDelayMs, ms);
}

void Delay2Dsp::loopGains (float fb, float cr, float pp, float& a, float& b)
{
    a = (1.0f - pp) * fb + pp * cr;
    b = (1.0f - pp) * cr + pp * fb;
    const float sum = a + b;
    if (sum > 1.0f)
    {
        a /= sum;
        b /= sum;
    }
}

void Delay2Dsp::mixGains (float mix, bool legacy, float& dry, float& wet)
{
    const float m = juce::jlimit (0.0f, 1.0f, mix);
    if (legacy)
    {
        dry = juce::jmin (1.0f, 2.0f * (1.0f - m));
        wet = juce::jmin (1.0f, 2.0f * m);
    }
    else
    {
        // gleichleistend: Summe aus trocken und (unkorreliertem) Echo bleibt etwa gleich laut
        dry = (float) std::cos (0.5 * pi * m);
        wet = (float) std::sin (0.5 * pi * m);
    }
}

//==============================================================================
void Delay2Dsp::FilterSet::set (float lowHz, float highHz, float reso, BandType type, float bHz, float bGainDb, float bQ, double sr)
{
    const double r = juce::jlimit (0.5, 12.0, (double) reso);
    lc12.set (Svf::Mode::highpass, lowHz, r, 0.0, sr);
    lc24a.set (Svf::Mode::highpass, lowHz, butterQ1, 0.0, sr);
    lc24b.set (Svf::Mode::highpass, lowHz, butterQ2 * r / butterQ, 0.0, sr);
    hc12.set (Svf::Mode::lowpass, highHz, r, 0.0, sr);
    hc24a.set (Svf::Mode::lowpass, highHz, butterQ1, 0.0, sr);
    hc24b.set (Svf::Mode::lowpass, highHz, butterQ2 * r / butterQ, 0.0, sr);

    const auto mode = type == BandType::bandpass ? Svf::Mode::bandpass
                    : type == BandType::notch    ? Svf::Mode::notch
                                                 : Svf::Mode::peak;
    band.set (mode, bHz, bQ, type == BandType::peak ? bGainDb : 0.0, sr);
}

void Delay2Dsp::FilterSet::reset()
{
    for (auto* f : { &lc12, &lc24a, &lc24b, &hc12, &hc24a, &hc24b, &band })
        f->reset();
}

float Delay2Dsp::FilterSet::process (float x, float lcOn, float lcSteep, float hcOn, float hcSteep, float bandMix)
{
    // alle Stufen laufen immer mit (Zustände bleiben stetig), umgeschaltet wird durch Überblenden
    float y = x;
    const float l12 = lc12.process (y), l24 = lc24b.process (lc24a.process (y));
    y += lcOn * (l12 + lcSteep * (l24 - l12) - y);
    const float h12 = hc12.process (y), h24 = hc24b.process (hc24a.process (y));
    y += hcOn * (h12 + hcSteep * (h24 - h12) - y);
    const float b = band.process (y);
    return y + bandMix * (b - y);
}

double Delay2Dsp::FilterSet::magnitude (double hz, double sr, bool lcOn, bool lcSteep, bool hcOn, bool hcSteep, bool bandOn) const
{
    std::complex<double> h (1.0, 0.0);
    if (lcOn)
        h *= lcSteep ? lc24a.response (hz, sr) * lc24b.response (hz, sr) : lc12.response (hz, sr);
    if (hcOn)
        h *= hcSteep ? hc24a.response (hz, sr) * hc24b.response (hz, sr) : hc12.response (hz, sr);
    if (bandOn)
        h *= band.response (hz, sr);
    return std::abs (h);
}

//==============================================================================
void Delay2Dsp::Shifter::prepare (double sr)
{
    window = sr * shifterWindowMs / 1000.0;
    const int size = juce::nextPowerOfTwo ((int) window + 16);
    buf.assign ((size_t) size, 0.0f);
    mask = size - 1;
    reset();
}

void Delay2Dsp::Shifter::reset()
{
    std::fill (buf.begin(), buf.end(), 0.0f);
    pos = 0;
    phase = 0.0;
}

float Delay2Dsp::Shifter::process (float x, double ratio)
{
    // zwei Leseköpfe im Abstand eines halben Fensters, Hann-Überblendung (Summe der Gewichte = 1)
    buf[(size_t) pos] = x;
    phase += (1.0 - ratio) / window;
    phase -= std::floor (phase);
    const double p2 = phase + 0.5 - std::floor (phase + 0.5);
    const float w1 = (float) std::pow (std::sin (pi * phase), 2.0);
    const float y = w1 * readHermite (buf, mask, pos - (2.0 + phase * window))
                  + (1.0f - w1) * readHermite (buf, mask, pos - (2.0 + p2 * window));
    pos = (pos + 1) & mask;
    return y;
}

float Delay2Dsp::Allpass::process (float x, float g)
{
    const float v = buf[(size_t) pos];
    const float w = x + g * v;
    buf[(size_t) pos] = w;
    if (++pos >= (int) buf.size())
        pos = 0;
    return v - g * w;
}

//==============================================================================
std::array<juce::SmoothedValue<float>*, 25> Delay2Dsp::linear() noexcept
{
    return { &feedback, &cross, &pingPong, &drive, &shiftOn, &modTime, &modFilter, &duck, &freeze, &lowCutOn, &highCutOn,
             &lowSteep, &highSteep, &bandOn, &bandGain, &lofi, &diffuse, &width, &dryGain, &wetGain,
             &flutter, &ageOn, &ageSteep, &ageSat, &ageBits };
}

std::array<juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative>*, 8> Delay2Dsp::multiplicative() noexcept
{
    return { &lowCutHz, &highCutHz, &resonance, &bandHz, &bandQ, &shiftRatio, &outGain, &ageHz };
}

void Delay2Dsp::prepare (double sr, int, int)
{
    sampleRate = sr;
    const double maxSamples = sr * (maxDelayMs + maxModMs) / 1000.0 + 16.0;
    const int size = juce::nextPowerOfTwo ((int) std::ceil (maxSamples));
    mask = size - 1;
    for (auto& l : line)
        l.assign ((size_t) size, 0.0f);
    for (auto& s : shifter)
        s.prepare (sr);
    for (int ch = 0; ch < 2; ++ch)
        for (int k = 0; k < 4; ++k)
            diffusers[ch][k].buf.assign ((size_t) juce::jmax (1, (int) std::lround (diffuseMs[k] * (ch == 1 ? diffuseRight : 1.0) * sr / 1000.0)), 0.0f);

    delayCoef = 1.0 - std::exp (-1.0 / (0.08 * sr));    // Band: Zeitänderung gleitet mit ~80 ms
    fadeInc = 1.0 / (digitalFadeMs * sr / 1000.0);
    envAttack = 1.0f - std::exp (-1.0f / (0.005f * (float) sr));
    envRelease = 1.0f - std::exp (-1.0f / (0.25f * (float) sr));

    for (auto* v : linear())
        v->reset (sr, 0.03);
    freeze.reset (sr, 0.05);
    bandOn.reset (sr, 0.02);
    for (auto* v : multiplicative())
        v->reset (sr, 0.05);

    reset();
}

void Delay2Dsp::reset()
{
    for (auto& l : line)
        std::fill (l.begin(), l.end(), 0.0f);
    for (auto& s : shifter)
        s.reset();
    for (auto& f : filters)
        f.reset();
    for (auto& side : diffusers)
        for (auto& a : side)
        {
            std::fill (a.buf.begin(), a.buf.end(), 0.0f);
            a.pos = 0;
        }
    for (int ch = 0; ch < 2; ++ch)
    {
        lofiHeld[ch] = 0.0f;
        lofiPhase[ch] = 0.0f;
        ageLp[ch].reset();
        ageLpA[ch].reset();
        ageLpB[ch].reset();
        flutterNoise[ch] = 0.0f;
        flutterPhase[ch] = ch == 0 ? 0.0 : 0.37;
        head[ch] = {};
    }
    writePos = 0;
    envelope = 0.0f;
    lfoPhase = 0.0;
    filterCountdown = 0;
    firstBlock = true;
}

void Delay2Dsp::process (juce::AudioBuffer<float>& buffer, const Settings& s)
{
    const double target[2] = { juce::jmax (3.0, effectiveTimeMs (s, 0) * sampleRate / 1000.0),
                               juce::jmax (3.0, effectiveTimeMs (s, 1) * sampleRate / 1000.0) };
    const float nyquistSafe = (float) (0.45 * sampleRate);
    const bool digital = s.mode == TimeMode::digital;   // Band und BBD gleiten
    const double flutterInc = 7.1 / sampleRate, flutterMax = maxFlutterMs * sampleRate / 1000.0;
    const float flutterNoiseCoef = (float) (1.0 - std::exp (-twoPi * 15.0 / sampleRate));

    feedback.setTargetValue (juce::jlimit (0.0f, 1.0f, s.feedback));
    cross.setTargetValue (juce::jlimit (0.0f, 1.0f, s.cross));
    pingPong.setTargetValue (s.pingPong ? 1.0f : 0.0f);
    drive.setTargetValue (juce::jlimit (0.0f, 1.0f, s.drive));
    const float semis = juce::jlimit (-12.0f, 12.0f, s.pitch);
    shiftOn.setTargetValue (std::abs (semis) > 0.01f ? 1.0f : 0.0f);
    shiftRatio.setTargetValue (std::pow (2.0f, semis / 12.0f));
    modTime.setTargetValue (juce::jlimit (0.0f, 1.0f, s.modTime));
    modFilter.setTargetValue (juce::jlimit (0.0f, 1.0f, s.modFilter));
    duck.setTargetValue (juce::jlimit (0.0f, 1.0f, s.duck));
    freeze.setTargetValue (s.freeze ? 1.0f : 0.0f);
    lofi.setTargetValue (juce::jlimit (0.0f, 1.0f, s.lofi));
    diffuse.setTargetValue (juce::jlimit (0.0f, 1.0f, s.diffuse));
    width.setTargetValue (juce::jlimit (0.0f, 2.0f, s.width));
    flutter.setTargetValue (juce::jlimit (0.0f, 1.0f, s.flutter));

    // Färbung je Modus und Alter
    {
        const float age = juce::jlimit (0.0f, 1.0f, s.age);
        float on = age > 0.0f ? 1.0f : 0.0f, hz = 20000.0f, steep = 0.0f, sat = 0.0f, bits = 0.0f;
        switch (s.mode)
        {
            case TimeMode::tape:    hz = 20000.0f * std::pow (0.2f, age); sat = 0.4f * age; break;            // Höhen weg, sättigt
            case TimeMode::bbd:     on = 1.0f; hz = 7000.0f * std::pow (0.35f, age); steep = 1.0f; sat = 0.2f + 0.4f * age; break;
            case TimeMode::digital: hz = 20000.0f * std::pow (0.25f, age); bits = age; break;                 // weniger Bits/Bandbreite
        }
        ageOn.setTargetValue (on);
        ageHz.setTargetValue (juce::jlimit (200.0f, nyquistSafe, hz));
        ageSteep.setTargetValue (steep);
        ageSat.setTargetValue (sat);
        ageBits.setTargetValue (bits);
    }
    float dg, wg;
    mixGains (s.mix, s.legacyMix, dg, wg);
    dryGain.setTargetValue (dg);
    wetGain.setTargetValue (wg);

    lowCutOn.setTargetValue (s.lowCutHz > lowCutOffHz ? 1.0f : 0.0f);
    highCutOn.setTargetValue (s.highCutHz < highCutOffHz ? 1.0f : 0.0f);
    lowSteep.setTargetValue (s.lowCutSteep ? 1.0f : 0.0f);
    highSteep.setTargetValue (s.highCutSteep ? 1.0f : 0.0f);
    lowCutHz.setTargetValue (juce::jlimit (10.0f, nyquistSafe, s.lowCutHz));
    highCutHz.setTargetValue (juce::jlimit (200.0f, nyquistSafe, s.highCutHz));
    resonance.setTargetValue (juce::jlimit (0.5f, 12.0f, s.resonance));
    bandHz.setTargetValue (juce::jlimit (20.0f, nyquistSafe, s.bandHz));
    bandQ.setTargetValue (juce::jlimit (0.1f, 20.0f, s.bandQ));
    bandGain.setTargetValue (juce::jlimit (-24.0f, 24.0f, s.bandGainDb));
    outGain.setTargetValue (juce::Decibels::decibelsToGain (juce::jlimit (-60.0f, 24.0f, s.outputDb), -100.0f));

    // Bandtyp wechseln: erst ausblenden, dann umschalten, dann wieder einblenden (kein Sprung in den Koeffizienten)
    if (s.bandType != activeBand && (firstBlock || bandOn.getCurrentValue() < 1.0e-3f))
        activeBand = s.bandType;
    bandOn.setTargetValue (s.bandType == activeBand && activeBand != BandType::off ? 1.0f : 0.0f);

    if (firstBlock)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            head[ch] = {};
            head[ch].a = target[ch];
        }
        for (auto* v : linear())
            v->setCurrentAndTargetValue (v->getTargetValue());
        for (auto* v : multiplicative())
            v->setCurrentAndTargetValue (v->getTargetValue());
        firstBlock = false;
    }

    const int n = buffer.getNumSamples();
    const int nc = juce::jmin (2, buffer.getNumChannels());
    const bool stereo = nc > 1;
    float* io[2] = { buffer.getWritePointer (0), stereo ? buffer.getWritePointer (1) : nullptr };

    const double lfoInc = juce::jlimit (0.01, 20.0, (double) s.modRate) / sampleRate;
    const double modMax = maxModMs * sampleRate / 1000.0;
    const double shiftComp = shifter[0].window * 0.5 + 2.0;   // mittlere Verzögerung des Pitch-Shifters

    for (int i = 0; i < n; ++i)
    {
        const float fb = feedback.getNextValue(), cr = cross.getNextValue(), pp = pingPong.getNextValue();
        const float dr = drive.getNextValue(), so = shiftOn.getNextValue(), ratio = shiftRatio.getNextValue();
        const float mt = modTime.getNextValue(), mf = modFilter.getNextValue(), dk = duck.getNextValue();
        const float fz = freeze.getNextValue(), dgi = dryGain.getNextValue(), wgi = wetGain.getNextValue();
        const float lc = lowCutHz.getNextValue(), hc = highCutHz.getNextValue(), og = outGain.getNextValue();
        const float lcOn = lowCutOn.getNextValue(), hcOn = highCutOn.getNextValue();
        const float lcSteep = lowSteep.getNextValue(), hcSteep = highSteep.getNextValue();
        const float reso = resonance.getNextValue(), bHz = bandHz.getNextValue(), bQ = bandQ.getNextValue();
        const float bGain = bandGain.getNextValue(), bOn = bandOn.getNextValue();
        const float lf = lofi.getNextValue(), df = diffuse.getNextValue(), wd = width.getNextValue();
        const float fl = flutter.getNextValue(), aOn = ageOn.getNextValue(), aSteep = ageSteep.getNextValue();
        const float aSat = ageSat.getNextValue(), aBits = ageBits.getNextValue(), aHz = ageHz.getNextValue();

        // Flutter: zwei schnelle, nicht harmonische Schwingungen plus gefiltertes Rauschen
        float flut[2];
        for (int ch = 0; ch < 2; ++ch)
        {
            flutterPhase[ch] += flutterInc;
            flutterPhase[ch] -= std::floor (flutterPhase[ch]);
            flutterNoise[ch] += (flutterRandom.nextFloat() * 2.0f - 1.0f - flutterNoise[ch]) * flutterNoiseCoef;
            flut[ch] = 0.55f * (float) std::sin (twoPi * flutterPhase[ch]) + 0.25f * (float) std::sin (twoPi * 1.63 * flutterPhase[ch] + ch)
                     + 2.5f * flutterNoise[ch];
        }

        lfoPhase += lfoInc;
        lfoPhase -= std::floor (lfoPhase);
        const float lfo[2] = { (float) std::sin (twoPi * lfoPhase), (float) std::sin (twoPi * (lfoPhase + 0.25)) };

        // Filter-Koeffizienten alle 16 Samples (LFO und Glättung sind langsam genug)
        if (--filterCountdown <= 0)
        {
            filterCountdown = 16;
            for (int ch = 0; ch < nc; ++ch)
            {
                const float oct = std::pow (2.0f, 2.0f * mf * lfo[ch]);
                filters[ch].set (juce::jlimit (10.0f, nyquistSafe, lc * oct), juce::jlimit (100.0f, nyquistSafe, hc * oct), reso,
                                 activeBand, juce::jlimit (20.0f, nyquistSafe, bHz * oct), bGain, bQ, sampleRate);
                ageLp[ch].set (Svf::Mode::lowpass, aHz, butterQ, 0.0, sampleRate);
                ageLpA[ch].set (Svf::Mode::lowpass, aHz, butterQ1, 0.0, sampleRate);
                ageLpB[ch].set (Svf::Mode::lowpass, aHz, butterQ2, 0.0, sampleRate);
            }
        }

        const float inL = io[0][i], inR = stereo ? io[1][i] : inL;

        // Ducking: Hüllkurve des Eingangs drückt das Echo
        const float level = juce::jmax (std::abs (inL), std::abs (inR));
        envelope += (level - envelope) * (level > envelope ? envAttack : envRelease);
        const float duckGain = 1.0f - dk * juce::jmin (1.0f, envelope * 2.0f);

        float echo[2] = {}, loopRead[2] = {}, raw[2] = {};
        const float modAmount = mt * (1.0f - fz);
        for (int ch = 0; ch < nc; ++ch)
        {
            auto& h = head[ch];
            if (h.fading)
            {
                h.x += fadeInc;
                if (h.x >= 1.0)
                {
                    h.a = h.b;
                    h.x = 0.0;
                    h.fading = false;
                }
            }
            if (! h.fading)
            {
                if (! digital)
                    h.a += juce::jlimit (-maxGlide, maxGlide, (target[ch] - h.a) * delayCoef);   // Band: gleiten
                else if (std::abs (target[ch] - h.a) > 0.5)
                {
                    h.b = target[ch];   // Digital: zur neuen Zeit überblenden
                    h.x = 0.0;
                    h.fading = true;
                }
            }

            const double shortest = h.fading ? juce::jmin (h.a, h.b) : h.a;
            const double wobble = modMax * modAmount * lfo[ch] + flutterMax * fl * (1.0f - fz) * flut[ch];
            const double mod = juce::jlimit (-0.5 * shortest, 0.5 * shortest, wobble);
            const float fadeW = h.fading ? (float) (0.5 - 0.5 * std::cos (pi * h.x)) : 0.0f;
            const auto& buf = line[ch];

            auto read = [&] (double offset)
            {
                const float va = readHermite (buf, mask, writePos - juce::jmax (3.0, h.a + offset));
                if (! h.fading)
                    return va;
                const float vb = readHermite (buf, mask, writePos - juce::jmax (3.0, h.b + offset));
                return va + fadeW * (vb - va);
            };

            echo[ch] = read (mod);
            raw[ch] = fz > 0.0f ? read (0.0) : 0.0f;

            // mit Pitch ist der Shifter Teil der Schleife - die Schleife liest um seine Verzögerung früher
            if (so > 1.0e-4f && shortest + mod - so * shiftComp > 3.0)
                loopRead[ch] = read (mod - so * shiftComp);
            else
                loopRead[ch] = echo[ch];
        }

        float loop[2];
        if (stereo)
        {
            float a, b;
            loopGains (fb, cr, pp, a, b);
            loop[0] = a * loopRead[0] + b * loopRead[1];
            loop[1] = a * loopRead[1] + b * loopRead[0];
        }
        else
        {
            loop[0] = juce::jmin (1.0f, fb + cr) * loopRead[0];
        }

        const float mono = 0.5f * (inL + inR);
        const float inject[2] = { (1.0f - pp) * inL + pp * mono, (1.0f - pp) * inR };
        const float diffuseG = 0.45f + 0.25f * df;
        const float lofiRate = (float) (24000.0 * std::pow (0.125, (double) lf) / sampleRate);
        const float lofiSteps = std::pow (2.0f, 15.0f - 11.0f * lf);
        const float lofiMix = juce::jmin (1.0f, 3.0f * lf);

        for (int ch = 0; ch < nc; ++ch)
        {
            float l = loop[ch];
            if (so > 1.0e-4f)
                l += so * (shifter[ch].process (l, ratio) - l);
            else
                shifter[ch].process (0.0f, 1.0);

            float w = (stereo ? inject[ch] : inL) * (1.0f - fz) + l;
            w = filters[ch].process (w, lcOn, lcSteep, hcOn, hcSteep, bOn);

            // Lo-Fi: Abtastrate (Halten) und Bittiefe sinken
            if (lofiMix > 0.0f)
            {
                lofiPhase[ch] += lofiRate;
                if (lofiPhase[ch] >= 1.0f)
                {
                    lofiPhase[ch] -= std::floor (lofiPhase[ch]);
                    lofiHeld[ch] = std::round (w * lofiSteps) / lofiSteps;
                }
                w += lofiMix * (lofiHeld[ch] - w);
            }
            else
            {
                lofiHeld[ch] = w;
            }

            // Diffuse: Allpass-Kette verschmiert die Echos (läuft immer mit, eingeblendet)
            float d = w;
            for (auto& ap : diffusers[ch])
                d = ap.process (d, diffuseG);
            w += df * (d - w);

            // Färbung je Modus (Alter): Tiefpass 12/24 dB, Sättigung, Bits
            {
                const float l12 = ageLp[ch].process (w), l24 = ageLpB[ch].process (ageLpA[ch].process (w));
                w += aOn * (l12 + aSteep * (l24 - l12) - w);
                w = saturate (w, aSat);
                if (aBits > 1.0e-4f)
                {
                    const float steps = std::pow (2.0f, 15.0f - 6.0f * aBits);
                    w += juce::jmin (1.0f, 4.0f * aBits) * (std::round (w * steps) / steps - w);
                }
            }

            w = safety (saturate (w, dr));
            if (fz > 0.0f)
                w += fz * (raw[ch] - w);   // Freeze: Inhalt kreist unverändert
            line[ch][(size_t) writePos] = w;
        }

        if (stereo)
        {
            // Stereobreite des Echos (Mitte/Seite)
            const float mid = 0.5f * (echo[0] + echo[1]), side = 0.5f * (echo[0] - echo[1]) * wd;
            echo[0] = mid + side;
            echo[1] = mid - side;
            io[0][i] = og * (dgi * inL + wgi * duckGain * echo[0]);
            io[1][i] = og * (dgi * inR + wgi * duckGain * echo[1]);
        }
        else
        {
            io[0][i] = og * (dgi * inL + wgi * duckGain * echo[0]);
        }

        writePos = (writePos + 1) & mask;
    }

    for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, n);
}
