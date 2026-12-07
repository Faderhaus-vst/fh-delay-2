// Messprogramm für FH Delay 2 - läuft im Release-CI, Release nur wenn alles grün ist.
#include "Delay2Dsp.h"
#include "PbTest.h"
#include <memory>

namespace
{
    constexpr double sr = 48000.0;
    constexpr int block = 512;

    /** Verarbeitet in Host-Blöcken (wie eine DAW). */
    void run (Delay2Dsp& dsp, pbtest::Buffer& b, const Delay2Dsp::Settings& s)
    {
        for (int start = 0; start < b.getNumSamples(); start += block)
        {
            const int len = juce::jmin (block, b.getNumSamples() - start);
            juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), b.getNumChannels(), start, len);
            dsp.process (view, s);
        }
    }

    std::unique_ptr<Delay2Dsp> fresh (int channels = 2)
    {
        auto d = std::make_unique<Delay2Dsp>();
        d->prepare (sr, block, channels);
        return d;
    }

    /** Neutrale Einstellung: nur Echo (Mix 100 %), kein Feedback, Filter offen, keine Modulation. */
    Delay2Dsp::Settings clean (float ms)
    {
        Delay2Dsp::Settings s;
        s.timeMs[0] = s.timeMs[1] = ms;
        s.feedback = 0.0f;
        s.mix = 1.0f;
        s.lowCutHz = 10.0f;
        s.highCutHz = 22000.0f;
        return s;
    }

    /** Index des größten Ausschlags in [from, to). */
    int peakIndex (const pbtest::Buffer& b, int ch, int from, int to)
    {
        int best = from;
        float m = -1.0f;
        for (int i = from; i < juce::jmin (to, b.getNumSamples()); ++i)
            if (std::abs (b.getSample (ch, i)) > m)
            {
                m = std::abs (b.getSample (ch, i));
                best = i;
            }
        return best;
    }

    pbtest::Buffer burst (double hz, double burstSec, double totalSec, float amp = 0.5f)
    {
        auto b = pbtest::silence (totalSec, sr);
        const int len = (int) (burstSec * sr);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < len; ++i)
            {
                const float env = (float) std::pow (std::sin (juce::MathConstants<double>::pi * i / len), 2.0);
                b.setSample (ch, i, amp * env * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / sr));
            }
        return b;
    }
}

int main()
{
    pbtest::Report r ("FH Delay 2");
    using pbtest::fmt;

    // --- Stille, Latenz -----------------------------------------------------------------
    {
        auto dsp = fresh();
        auto s = clean (300.0f);
        s.feedback = 0.6f;
        s.drive = 0.7f;
        s.modTime = 1.0f;
        auto x = pbtest::silence (1.0, sr);
        run (*dsp, x, s);
        r.check (pbtest::peak (x) < 1.0e-6f, "Stille bleibt still (mit Feedback, Drive, Modulation)");
    }
    {
        auto dsp = fresh();
        auto s = clean (100.0f);
        s.mix = 0.5f;
        s.legacyMix = true;   // Mischung wie 1.0: bei 50 % trocken voll
        auto x = pbtest::impulse ((int) sr / 2, 1000);
        run (*dsp, x, s);
        r.check (peakIndex (x, 0, 0, 2000) == 1000 && pbtest::near (x.getSample (0, 1000), 1.0f, 1.0e-4f),
                 "Latenz 0: trockenes Signal kommt unverzögert und unverändert (Mix 50 %)");
    }

    // --- Echo-Zeiten --------------------------------------------------------------------
    for (float ms : { 1.0f, 37.5f, 250.0f, 1000.0f, 3999.0f })
    {
        auto dsp = fresh();
        auto s = clean (ms);
        const int at = 1000, expected = at + (int) std::lround (ms * sr / 1000.0);
        auto x = pbtest::impulse (expected + 4000, at);
        run (*dsp, x, s);
        const int got = peakIndex (x, 0, at + 2, x.getNumSamples());
        const int gotR = peakIndex (x, 1, at + 2, x.getNumSamples());
        r.check (std::abs (got - expected) <= 1 && std::abs (gotR - expected) <= 1,
                 "Echozeit " + fmt (ms, 1) + " ms: L " + fmt ((float) ((got - at) * 1000.0 / sr), 2) + " ms, R "
                     + fmt ((float) ((gotR - at) * 1000.0 / sr), 2) + " ms");
    }
    {
        auto dsp = fresh();
        auto s = clean (200.0f);
        s.link = false;
        s.timeMs[1] = 450.0f;
        const int at = 500;
        auto x = pbtest::impulse ((int) sr, at);
        run (*dsp, x, s);
        const int l = peakIndex (x, 0, at + 2, x.getNumSamples()) - at, rr = peakIndex (x, 1, at + 2, x.getNumSamples()) - at;
        r.check (l == 9600 && rr == 21600, "Getrennte Zeiten (Link aus): L " + juce::String (l) + " / R " + juce::String (rr)
                                              + " Samples (soll 9600 / 21600)");
    }
    {
        auto dsp = fresh();
        auto s = clean (200.0f);
        s.link = true;
        s.timeMs[1] = 450.0f;   // wird ignoriert
        auto x = pbtest::impulse ((int) sr, 500);
        run (*dsp, x, s);
        r.check (peakIndex (x, 1, 502, x.getNumSamples()) - 500 == 9600, "Link: R folgt L");
    }

    // --- Tempo-Sync ---------------------------------------------------------------------
    const auto names = Delay2Dsp::divisionNames();
    struct SyncCase { const char* div; double bpm; double expectMs; };
    for (auto c : { SyncCase { "1/4", 120.0, 500.0 }, SyncCase { "1/8.", 140.0, 321.4286 },
                    SyncCase { "1/16T", 90.0, 111.1111 }, SyncCase { "1/2", 87.0, 1379.3103 } })
    {
        auto dsp = fresh();
        auto s = clean (1000.0f);
        s.division[0] = names.indexOf (c.div);
        s.bpm = c.bpm;
        const int at = 500;
        const int expected = at + (int) std::lround (c.expectMs * sr / 1000.0);
        auto x = pbtest::impulse (expected + 4000, at);
        run (*dsp, x, s);
        const int got = peakIndex (x, 0, at + 2, x.getNumSamples());
        const float gotMs = (float) ((got - at) * 1000.0 / sr);
        r.check (s.division[0] > 0 && std::abs (got - expected) <= 1,
                 juce::String (c.div) + " bei " + fmt ((float) c.bpm, 0) + " BPM: " + fmt (gotMs, 2) + " ms (soll "
                     + fmt ((float) c.expectMs, 2) + ")");
    }

    // --- Feedback klingt ab --------------------------------------------------------------
    {
        auto dsp = fresh();
        auto s = clean (250.0f);
        s.feedback = 0.5f;
        auto x = burst (1000.0, 0.05, 2.0);
        run (*dsp, x, s);
        const int T = 12000, w = 2400;
        float lv[5];
        for (int k = 1; k <= 5; ++k)
            lv[k - 1] = pbtest::rmsDb (x, k * T, w);
        bool ok = true;
        juce::String txt;
        for (int k = 1; k < 5; ++k)
        {
            const float step = lv[k] - lv[k - 1];
            ok = ok && pbtest::near (step, -6.02f, 0.3f);
            txt << fmt (step, 2) << " ";
        }
        r.check (ok, "Feedback 50 %: je Echo -6,02 dB (gemessen " + txt.trim() + ")");
    }
    {
        // 100 % Feedback mit Filter und Drive: darf nicht aufschaukeln, endlich, beschränkt
        auto dsp = fresh();
        auto s = clean (120.0f);
        s.feedback = 1.0f;
        s.cross = 1.0f;
        s.drive = 1.0f;
        s.lowCutHz = 200.0f;
        s.highCutHz = 4000.0f;
        auto x = burst (300.0, 0.1, 8.0, 1.0f);
        run (*dsp, x, s);
        const float late = pbtest::peak (x, (int) (6.0 * sr));
        r.check (pbtest::allFinite (x) && pbtest::peak (x) < 2.5f && late < 0.3f,
                 "Feedback 100 % + Cross 100 % + Drive + Filter: beschränkt und klingt ab (nach 6 s "
                     + fmt (pbtest::toDb (late), 1) + " dB)");
    }
    {
        // Low Cut / High Cut im Feedback: Wiederholungen werden dunkler bzw. dünner
        auto dsp = fresh();
        auto s = clean (200.0f);
        s.feedback = 0.9f;
        s.highCutHz = 2000.0f;
        auto x = burst (6000.0, 0.05, 1.0);
        run (*dsp, x, s);
        const float e1 = pbtest::rmsDb (x, 9600, 2400), e3 = pbtest::rmsDb (x, 3 * 9600, 2400);
        r.check (e1 < -12.0f && e3 < e1 - 20.0f,
                 "High Cut 2 kHz: 6 kHz im 1. Echo " + fmt (e1 + 9.0f, 1) + " dB, im 3. " + fmt (e3 + 9.0f, 1) + " dB (rel.)");
    }
    {
        auto dsp = fresh();
        auto s = clean (200.0f);
        s.feedback = 0.9f;
        s.lowCutHz = 1000.0f;
        auto x = burst (100.0, 0.08, 1.0);
        run (*dsp, x, s);
        const float e1 = pbtest::rmsDb (x, 9600, 4000), e3 = pbtest::rmsDb (x, 3 * 9600, 4000);
        r.check (e1 < -20.0f && e3 < e1 - 30.0f, "Low Cut 1 kHz: 100 Hz im 1. Echo " + fmt (e1, 1) + " dB, im 3. " + fmt (e3, 1) + " dB");
    }

    // --- Ping-Pong, Cross-Feedback --------------------------------------------------------
    {
        auto dsp = fresh();
        auto s = clean (100.0f);
        s.pingPong = true;
        s.feedback = 0.5f;
        const int at = 100, T = 4800;
        auto x = pbtest::impulse ((int) sr, at);
        run (*dsp, x, s);
        auto lvl = [&] (int ch, int k) { return std::abs (x.getSample (ch, at + k * T)); };
        r.check (lvl (0, 1) > 0.9f && lvl (1, 1) < 1.0e-4f && lvl (1, 2) > 0.45f && lvl (0, 2) < 1.0e-4f
                     && lvl (0, 3) > 0.2f && lvl (1, 3) < 1.0e-4f,
                 "Ping-Pong: Echos abwechselnd L, R, L (" + fmt (lvl (0, 1)) + ", " + fmt (lvl (1, 2)) + ", " + fmt (lvl (0, 3)) + ")");
    }
    {
        auto dsp = fresh();
        auto s = clean (100.0f);
        s.link = false;
        s.timeMs[1] = 150.0f;
        s.cross = 0.5f;
        const int at = 100;
        auto x = pbtest::impulse ((int) sr, at);
        x.clear (1, 0, x.getNumSamples());   // nur links hinein
        run (*dsp, x, s);
        const int rPeak = peakIndex (x, 1, at + 2, x.getNumSamples());
        r.check (rPeak - at == 4800 + 7200 && pbtest::near (std::abs (x.getSample (1, rPeak)), 0.5f, 0.01f),
                 "Cross-Feedback 50 %: L-Echo erscheint nach L+R-Zeit rechts (" + juce::String (rPeak - at) + " Samples, Pegel "
                     + fmt (std::abs (x.getSample (1, rPeak))) + ")");
    }

    // --- Freeze -------------------------------------------------------------------------
    {
        auto dsp = fresh();
        auto s = clean (300.0f);
        s.feedback = 0.3f;
        s.highCutHz = 3000.0f;
        s.drive = 0.5f;
        auto x = pbtest::noise (0.6, sr, 0.5f);
        run (*dsp, x, s);
        s.freeze = true;
        auto hold = pbtest::noise (4.0, sr, 0.5f, 2, 7);   // neuer Eingang darf nicht hinein
        run (*dsp, hold, s);
        const int T = 14400;
        const float a = pbtest::rmsDb (hold, T, T), b = pbtest::rmsDb (hold, 12 * T, T);
        // Inhalt nach 1 und nach 12 Durchläufen: gleiche Hülle, praktisch gleicher Inhalt
        float diff = 0.0f;
        for (int i = 0; i < T; ++i)
            diff = juce::jmax (diff, std::abs (hold.getSample (0, T + i) - hold.getSample (0, 12 * T + i)));
        r.check (pbtest::near (a, b, 0.1f) && a > -30.0f && diff < 1.0e-3f,
                 "Freeze hält: Pegel " + fmt (a, 2) + " / " + fmt (b, 2) + " dB nach 1 / 12 Durchläufen, Abweichung "
                     + fmt (pbtest::toDb (diff), 1) + " dB");
        // trocken aus: Mix 100 % -> Ausgang = gehaltenes Echo, Eingang nicht hörbar
        s.freeze = false;
        s.feedback = 0.0f;
        auto after = pbtest::silence (1.0, sr);
        run (*dsp, after, s);
        r.check (pbtest::peak (after, (int) (0.4 * sr)) < 1.0e-4f, "Freeze aus, Feedback 0: Linie leert sich");
    }

    // --- Pitch, Modulation, Ducking --------------------------------------------------------
    {
        auto dsp = fresh();
        auto s = clean (300.0f);
        s.feedback = 0.8f;
        s.pitch = 12.0f;
        auto x = burst (500.0, 0.15, 1.2);
        run (*dsp, x, s);
        const int T = 14400, w = 4800;
        const float e1lo = pbtest::magnitudeAt (x, 500.0, sr, 0, T + 1200, w);
        const float e2lo = pbtest::magnitudeAt (x, 500.0, sr, 0, 2 * T + 1200, w), e2hi = pbtest::magnitudeAt (x, 1000.0, sr, 0, 2 * T + 1200, w);
        r.check (e1lo > 0.15f && e2hi > 4.0f * e2lo, "Pitch +12: 1. Echo 500 Hz, 2. Echo 1000 Hz (" + fmt (pbtest::toDb (e2hi), 1)
                                                        + " dB gegen " + fmt (pbtest::toDb (e2lo), 1) + " dB bei 500 Hz)");
    }
    {
        auto dsp = fresh();
        auto s = clean (100.0f);
        s.modTime = 1.0f;
        s.modRate = 2.0f;
        auto x = pbtest::sine (1000.0, 2.0, sr, 0.5f);
        run (*dsp, x, s);
        // Wobble: Phase des Echos wandert -> Tonhöhe schwankt, Pegel bleibt
        int crossings[2] = { 0, 0 };
        for (int part = 0; part < 2; ++part)
        {
            const int from = (int) sr + part * 6000;
            for (int i = from + 1; i < from + 6000; ++i)
                crossings[part] += (x.getSample (0, i - 1) < 0.0f && x.getSample (0, i) >= 0.0f) ? 1 : 0;
        }
        const float lvl = pbtest::rmsDb (x, (int) sr, (int) sr / 2);
        r.check (crossings[0] != crossings[1] && pbtest::near (lvl, pbtest::toDb (0.5f / std::sqrt (2.0f)), 0.3f),
                 "Zeit-Modulation: Tonhöhe schwankt (" + juce::String (crossings[0]) + " / " + juce::String (crossings[1])
                     + " Nulldurchgänge je 125 ms), Pegel " + fmt (lvl, 2) + " dB");
    }
    {
        float level[2];
        for (int k = 0; k < 2; ++k)
        {
            auto dsp = fresh();
            auto s = clean (50.0f);
            s.duck = k == 0 ? 0.0f : 1.0f;
            auto x = pbtest::sine (400.0, 1.0, sr, 0.5f);
            run (*dsp, x, s);
            level[k] = pbtest::rmsDb (x, (int) (0.5 * sr), (int) (0.4 * sr));
        }
        r.check (level[1] < level[0] - 20.0f, "Ducking 100 %: Echo bei spielendem Eingang " + fmt (level[1] - level[0], 1) + " dB");
    }

    // --- Mix, Output -----------------------------------------------------------------------
    {
        auto dsp = fresh();
        auto s = clean (100.0f);
        s.mix = 0.0f;
        s.outputDb = -6.0f;
        auto x = pbtest::sine (1000.0, 0.5, sr, 0.5f);
        run (*dsp, x, s);
        r.check (pbtest::near (pbtest::peakDb (x, 4800), -6.02f - 6.0f, 0.05f), "Mix 0 %, Output -6 dB: nur trocken, -6 dB");
    }

    // --- Glätte: Zeitsprünge, Regler-Sprünge ---------------------------------------------
    {
        // Zeitsprünge: Echo gleitet wie ein Band. 200 Hz, 0,4: unverändert höchstens 0,0105 je Sample;
        // bei 3-facher Lesegeschwindigkeit 0,031. Ein Sprung im Signal wäre bis 0,8.
        auto dsp = fresh();
        auto s = clean (300.0f);
        auto x = pbtest::sine (200.0, 9.0, sr, 0.4f);
        const float times[] = { 300.0f, 20.0f, 2000.0f, 5.0f, 800.0f, 1.0f, 3999.0f, 50.0f, 700.0f };
        const int seg = x.getNumSamples() / (int) std::size (times);
        for (int k = 0; k < (int) std::size (times); ++k)
        {
            s.timeMs[0] = s.timeMs[1] = times[k];
            s.division[0] = k == 4 ? names.indexOf ("1/8") : (k == 8 ? names.indexOf ("1/1") : 0);
            juce::AudioBuffer<float> view (x.getArrayOfWritePointers(), 2, k * seg, seg);
            run (*dsp, view, s);
        }
        const float step = juce::jmax (pbtest::maxStep (x, 0), pbtest::maxStep (x, 1));
        r.check (step < 0.05f && pbtest::allFinite (x), "Zeit- und Taktsprünge (1 ms .. 4 s) gleiten ohne Knackser (größter Schritt "
                                                        + fmt (step, 3) + ", Grenze 0,05)");
    }
    {
        // Schalter und Regler springen bei fester Zeit
        auto dsp = fresh();
        auto s = clean (300.0f);
        s.mix = 0.5f;
        s.feedback = 0.5f;
        auto x = pbtest::sine (200.0, 8.0, sr, 0.4f);
        constexpr int parts = 10;
        const int seg = x.getNumSamples() / parts;
        for (int k = 0; k < parts; ++k)
        {
            s.pingPong = k % 2 == 1;
            s.freeze = k == 5 || k == 6;
            s.pitch = k == 3 ? 7.0f : (k == 7 ? -12.0f : 0.0f);
            s.drive = k == 2 ? 1.0f : 0.0f;
            s.link = k != 8;
            s.timeMs[1] = 450.0f;
            s.cross = k == 4 ? 0.5f : 0.0f;
            s.lowCutHz = k == 9 ? 600.0f : 10.0f;
            s.highCutHz = k == 9 ? 1500.0f : 22000.0f;
            s.duck = k == 1 ? 1.0f : 0.0f;
            s.mix = k == 8 ? 1.0f : 0.5f;
            juce::AudioBuffer<float> view (x.getArrayOfWritePointers(), 2, k * seg, seg);
            run (*dsp, view, s);
        }
        const float step = juce::jmax (pbtest::maxStep (x, 0), pbtest::maxStep (x, 1));
        r.check (step < 0.08f && pbtest::allFinite (x), "Ping-Pong, Freeze, Pitch, Drive, Link, Cross, Filter, Duck, Mix schalten ohne Knackser "
                                                        "(größter Schritt " + fmt (step, 3) + ", Grenze 0,08)");
    }

    // --- Zufällige Automation: keine NaN, beschränkt; Mono -----------------------------------
    {
        auto dsp = fresh();
        juce::Random rng (42);
        auto x = pbtest::noise (20.0, sr, 0.8f);
        Delay2Dsp::Settings s;
        bool ok = true;
        for (int start = 0; start < x.getNumSamples(); start += block)
        {
            if ((start / block) % 20 == 0)
            {
                s.timeMs[0] = 1.0f + rng.nextFloat() * 3999.0f;
                s.timeMs[1] = 1.0f + rng.nextFloat() * 3999.0f;
                s.division[0] = rng.nextInt (names.size());
                s.division[1] = rng.nextInt (names.size());
                s.link = rng.nextBool();
                s.bpm = 20.0 + rng.nextDouble() * 280.0;
                s.feedback = rng.nextFloat();
                s.cross = rng.nextFloat();
                s.pingPong = rng.nextBool();
                s.lowCutHz = 10.0f + rng.nextFloat() * 5000.0f;
                s.highCutHz = 200.0f + rng.nextFloat() * 22000.0f;
                s.drive = rng.nextFloat();
                s.pitch = rng.nextFloat() * 24.0f - 12.0f;
                s.modRate = rng.nextFloat() * 10.0f;
                s.modTime = rng.nextFloat();
                s.modFilter = rng.nextFloat();
                s.duck = rng.nextFloat();
                s.freeze = rng.nextInt (6) == 0;
                s.mix = rng.nextFloat();
                s.offsetMs = rng.nextFloat() * 100.0f - 50.0f;
                s.mode = (Delay2Dsp::TimeMode) rng.nextInt (3);
                s.age = rng.nextFloat();
                s.flutter = rng.nextFloat();
                s.lowCutSteep = rng.nextBool();
                s.highCutSteep = rng.nextBool();
                s.resonance = 0.5f + rng.nextFloat() * 9.5f;
                s.bandType = (Delay2Dsp::BandType) rng.nextInt (4);
                s.bandHz = 20.0f + rng.nextFloat() * 18000.0f;
                s.bandGainDb = rng.nextFloat() * 36.0f - 18.0f;
                s.bandQ = 0.2f + rng.nextFloat() * 10.0f;
                s.lofi = rng.nextFloat();
                s.diffuse = rng.nextFloat();
                s.width = rng.nextFloat() * 2.0f;
            }
            const int len = juce::jmin (block, x.getNumSamples() - start);
            juce::AudioBuffer<float> view (x.getArrayOfWritePointers(), 2, start, len);
            dsp->process (view, s);
        }
        ok = pbtest::allFinite (x) && pbtest::peak (x) < 4.0f;
        r.check (ok, "20 s zufällige Automation aller Regler: keine NaN, Spitze " + fmt (pbtest::peakDb (x), 1) + " dBFS");
    }
    {
        auto dsp = fresh (1);
        auto s = clean (100.0f);
        s.feedback = 0.5f;
        s.pingPong = true;
        auto x = pbtest::impulse ((int) sr / 2, 100, 1);
        run (*dsp, x, s);
        r.check (pbtest::near (x.getSample (0, 4900), 1.0f, 1.0e-3f) && pbtest::near (x.getSample (0, 9700), 0.5f, 1.0e-3f)
                     && pbtest::allFinite (x),
                 "Mono: Echo bei 100 ms, 2. Echo halb so laut");
    }
    {
        // Abtastraten
        bool ok = true;
        for (double rate : { 44100.0, 96000.0, 192000.0 })
        {
            Delay2Dsp d;
            d.prepare (rate, block, 2);
            auto s = clean (250.0f);
            auto x = pbtest::impulse ((int) rate, 10);
            for (int start = 0; start < x.getNumSamples(); start += block)
            {
                juce::AudioBuffer<float> view (x.getArrayOfWritePointers(), 2, start, juce::jmin (block, x.getNumSamples() - start));
                d.process (view, s);
            }
            ok = ok && std::abs (pbtest::indexOfPeak (x) - 10 - (int) std::lround (0.25 * rate)) <= 1;
        }
        r.check (ok, "Echozeit stimmt auch bei 44,1 / 96 / 192 kHz");
    }

    //==========================================================================================
    // 1.1
    //==========================================================================================

    // --- Mischung: gleichleistend, alte Projekte wie 1.0 ---------------------------------------
    {
        auto dsp = fresh();
        auto s = clean (100.0f);
        s.mix = 0.35f;
        auto x = pbtest::impulse ((int) sr / 2, 100);
        run (*dsp, x, s);
        const float dry = x.getSample (0, 100), wet = x.getSample (0, 100 + 4800);
        r.check (pbtest::near (dry * dry + wet * wet, 1.0f, 1.0e-3f) && pbtest::near (dry, 0.8526f, 1.0e-3f),
                 "Mix 35 % gleichleistend: trocken " + fmt (dry, 3) + ", Echo " + fmt (wet, 3) + " (Summe der Leistung 1)");

        auto legacy = fresh();
        s.legacyMix = true;
        auto y = pbtest::impulse ((int) sr / 2, 100);
        run (*legacy, y, s);
        r.check (pbtest::near (y.getSample (0, 100), 1.0f, 1.0e-4f) && pbtest::near (y.getSample (0, 4900), 0.7f, 1.0e-3f),
                 "Alte Projekte (1.0-Mischung): Mix 35 % = trocken 1,0, Echo 0,7");
    }
    {
        // Standard-Einstellung des Plugins (Feedback 40 %, Mix 35 %, Filter 80 Hz / 8 kHz): Pegel steigt kaum
        auto dsp = fresh();
        Delay2Dsp::Settings s;
        s.timeMs[0] = s.timeMs[1] = 375.0f;
        s.offsetMs = 6.0f;
        s.lowCutHz = 80.0f;
        s.highCutHz = 8000.0f;
        auto x = pbtest::noise (6.0, sr, 0.25f);
        const float inDb = pbtest::rmsDb (x, (int) (3.0 * sr), (int) (3.0 * sr));
        run (*dsp, x, s);
        const float gain = pbtest::rmsDb (x, (int) (3.0 * sr), (int) (3.0 * sr)) - inDb;
        r.check (std::abs (gain) < 1.0f, "Standardwerte, Rauschen: Pegel ändert sich um " + fmt (gain, 2) + " dB (1.0: +4,7 dB)");
    }

    // --- L/R-Versatz, Breite --------------------------------------------------------------------
    {
        auto dsp = fresh();
        auto s = clean (200.0f);
        s.offsetMs = 6.0f;
        auto x = pbtest::impulse ((int) sr, 500);
        run (*dsp, x, s);
        const int l = peakIndex (x, 0, 502, x.getNumSamples()) - 500, rr = peakIndex (x, 1, 502, x.getNumSamples()) - 500;
        r.check (l == 9600 && rr == 9600 + 288, "Versatz +6 ms: L " + juce::String (l) + ", R " + juce::String (rr) + " Samples (soll 9600 / 9888)");
    }
    {
        auto corr = [&] (float widthValue)
        {
            auto dsp = fresh();
            auto s = clean (200.0f);
            s.offsetMs = 6.0f;
            s.width = widthValue;
            auto x = pbtest::noise (2.0, sr, 0.3f, 1);
            pbtest::Buffer st (2, x.getNumSamples());
            st.copyFrom (0, 0, x, 0, 0, x.getNumSamples());
            st.copyFrom (1, 0, x, 0, 0, x.getNumSamples());
            run (*dsp, st, s);
            double lr = 0, ll = 0, rr = 0;
            for (int i = (int) sr; i < st.getNumSamples(); ++i)
            {
                const double a = st.getSample (0, i), b = st.getSample (1, i);
                lr += a * b; ll += a * a; rr += b * b;
            }
            return (float) (lr / std::sqrt (ll * rr + 1.0e-30));
        };
        const float c1 = corr (1.0f), c0 = corr (0.0f);
        r.check (c1 < 0.5f && c0 > 0.999f, "Mono-Rauschen, Echo mit Versatz: Korrelation " + fmt (c1, 3) + " (Breite 100 %), "
                                               + fmt (c0, 4) + " (Breite 0 %)");
    }

    // --- Filter: Resonanz, Flanke, Band ----------------------------------------------------------
    auto echoGainDb = [&] (Delay2Dsp::Settings s, double hz)
    {
        auto dsp = fresh();
        auto x = pbtest::sine (hz, 1.0, sr, 0.1f);
        run (*dsp, x, s);
        return pbtest::toDb (pbtest::magnitudeAt (x, hz, sr, 0, (int) (0.5 * sr), (int) (0.4 * sr)) / 0.1f);
    };
    {
        auto s = clean (50.0f);
        s.highCutHz = 1000.0f;
        s.resonance = 5.0f;
        const float atFc = echoGainDb (s, 1000.0), below = echoGainDb (s, 200.0);
        r.check (pbtest::near (atFc, 13.98f, 0.5f) && std::abs (below) < 1.0f,
                 "High Cut 1 kHz, Resonanz 5: Überhöhung " + fmt (atFc, 2) + " dB (soll 13,98), 200 Hz " + fmt (below, 2) + " dB");
    }
    {
        auto s = clean (50.0f);
        s.highCutHz = 1000.0f;
        const float g12 = echoGainDb (s, 4000.0);
        s.highCutSteep = true;
        const float g24 = echoGainDb (s, 4000.0);
        s.highCutSteep = false;
        s.lowCutHz = 1000.0f;
        s.highCutHz = 22000.0f;
        s.lowCutSteep = true;
        const float l24 = echoGainDb (s, 250.0);
        r.check (pbtest::near (g12, -24.1f, 1.0f) && pbtest::near (g24, -48.2f, 1.5f) && pbtest::near (l24, -48.2f, 1.5f),
                 "Flanke: High Cut 1 kHz bei 4 kHz " + fmt (g12, 1) + " dB (12 dB) / " + fmt (g24, 1) + " dB (24 dB), Low Cut 24 dB bei 250 Hz "
                     + fmt (l24, 1) + " dB");
    }
    {
        auto s = clean (50.0f);
        s.bandType = Delay2Dsp::BandType::peak;
        s.bandHz = 1000.0f;
        s.bandGainDb = 12.0f;
        s.bandQ = 1.0f;
        const float peak = echoGainDb (s, 1000.0), far = echoGainDb (s, 50.0);
        s.bandType = Delay2Dsp::BandType::notch;
        const float notch = echoGainDb (s, 1000.0);
        s.bandType = Delay2Dsp::BandType::bandpass;
        s.bandQ = 2.0f;
        const float bpC = echoGainDb (s, 1000.0), bpLow = echoGainDb (s, 125.0);
        r.check (pbtest::near (peak, 12.0f, 0.3f) && std::abs (far) < 0.5f && notch < -30.0f && std::abs (bpC) < 0.3f && bpLow < -20.0f,
                 "Band 1 kHz: Glocke +12 dB -> " + fmt (peak, 2) + " dB, Kerbe " + fmt (notch, 1) + " dB, Bandpass " + fmt (bpC, 2)
                     + " dB / 125 Hz " + fmt (bpLow, 1) + " dB");
    }

    // --- Lo-Fi, Diffuse ---------------------------------------------------------------------------
    {
        auto distortion = [&] (float amount)
        {
            auto dsp = fresh();
            auto s = clean (50.0f);
            s.lofi = amount;
            auto x = pbtest::sine (1000.0, 1.0, sr, 0.5f);
            run (*dsp, x, s);
            const int from = (int) (0.5 * sr), len = (int) (0.4 * sr);
            const float fund = pbtest::magnitudeAt (x, 1000.0, sr, 0, from, len) / std::sqrt (2.0f);
            const float total = pbtest::rms (x, from, len);
            return pbtest::toDb (std::sqrt (juce::jmax (0.0f, total * total - fund * fund)) / fund);
        };
        const float d0 = distortion (0.0f), d1 = distortion (1.0f);
        r.check (d0 < -80.0f && d1 > -20.0f, "Lo-Fi: Verzerrung im Echo " + fmt (d0, 1) + " dB (aus) / " + fmt (d1, 1) + " dB (100 %)");
    }
    {
        auto dsp = fresh();
        auto s = clean (100.0f);
        s.diffuse = 1.0f;
        auto x = pbtest::impulse ((int) sr / 2, 100);
        run (*dsp, x, s);
        const int from = 100 + 4800 - 4;
        double energy = 0.0;
        for (int i = from; i < from + (int) (0.09 * sr); ++i)
            energy += (double) x.getSample (0, i) * x.getSample (0, i);
        const float pk = pbtest::peak (x, from, (int) (0.09 * sr), 0);
        r.check (pk < 0.8f && pbtest::near (pbtest::toDb ((float) std::sqrt (energy)), 0.0f, 0.5f),
                 "Diffuse 100 %: Echo-Spitze " + fmt (pk, 2) + " (verschmiert), Energie " + fmt (pbtest::toDb ((float) std::sqrt (energy)), 2) + " dB");
    }

    // --- Tape / Digital ----------------------------------------------------------------------------
    {
        auto pitchDuringChange = [&] (Delay2Dsp::TimeMode mode, float& step)
        {
            auto dsp = fresh();
            auto s = clean (300.0f);
            s.mode = mode;
            auto x = pbtest::sine (500.0, 2.0, sr, 0.4f);
            const int half = (int) sr;
            juce::AudioBuffer<float> a (x.getArrayOfWritePointers(), 2, 0, half);
            run (*dsp, a, s);
            s.timeMs[0] = s.timeMs[1] = 450.0f;
            juce::AudioBuffer<float> b (x.getArrayOfWritePointers(), 2, half, x.getNumSamples() - half);
            run (*dsp, b, s);
            step = pbtest::maxStep (x, 0);
            // Anteil von 500 Hz während des Wechsels (100 ms ab dem Sprung)
            const int len = (int) (0.1 * sr);
            const float fund = pbtest::magnitudeAt (x, 500.0, sr, 0, half, len) / std::sqrt (2.0f);
            const float total = pbtest::rms (x, half, len);
            return fund / juce::jmax (1.0e-9f, total);
        };
        float stepTape, stepDigital;
        const float tape = pitchDuringChange (Delay2Dsp::TimeMode::tape, stepTape);
        const float digital = pitchDuringChange (Delay2Dsp::TimeMode::digital, stepDigital);
        r.check (digital > 0.97f && tape < 0.8f && stepDigital < 0.04f && stepTape < 0.05f,
                 "Zeitwechsel 300 -> 450 ms: Digital behält die Tonhöhe (" + fmt (digital * 100.0f, 1) + " % bei 500 Hz), Band gleitet ("
                     + fmt (tape * 100.0f, 1) + " %), beide ohne Knackser");
    }
    {
        // Digital: Echo landet nach dem Wechsel exakt auf der neuen Zeit
        auto dsp = fresh();
        auto s = clean (300.0f);
        s.mode = Delay2Dsp::TimeMode::digital;
        auto pre = pbtest::silence (0.5, sr);
        run (*dsp, pre, s);
        s.timeMs[0] = s.timeMs[1] = 120.0f;
        auto x = pbtest::impulse ((int) sr, 6000);
        run (*dsp, x, s);
        r.check (peakIndex (x, 0, 6002, x.getNumSamples()) - 6000 == 5760, "Digital: nach dem Wechsel Echo genau bei 120 ms");
    }

    // --- Modus-Färbung (Alter), Flutter -----------------------------------------------------------
    {
        auto modeGain = [&] (Delay2Dsp::TimeMode mode, float age, double hz)
        {
            auto s = clean (50.0f);
            s.mode = mode;
            s.age = age;
            return echoGainDb (s, hz);
        };
        const float tape0 = modeGain (Delay2Dsp::TimeMode::tape, 0.0f, 8000.0);
        const float tape1 = modeGain (Delay2Dsp::TimeMode::tape, 1.0f, 8000.0);
        const float bbd0 = modeGain (Delay2Dsp::TimeMode::bbd, 0.0f, 8000.0), bbd0low = modeGain (Delay2Dsp::TimeMode::bbd, 0.0f, 500.0);
        const float bbd1 = modeGain (Delay2Dsp::TimeMode::bbd, 1.0f, 8000.0);
        const float dig0 = modeGain (Delay2Dsp::TimeMode::digital, 0.0f, 8000.0);
        const float dig1 = modeGain (Delay2Dsp::TimeMode::digital, 1.0f, 8000.0);
        r.check (std::abs (tape0) < 0.05f && std::abs (dig0) < 0.05f && tape1 < -6.0f && bbd0 < -3.0f && std::abs (bbd0low) < 1.0f
                     && bbd1 < bbd0 - 20.0f && dig1 < -6.0f,
                 "Alter, Echo bei 8 kHz: Band " + fmt (tape0, 1) + " / " + fmt (tape1, 1) + " dB, BBD " + fmt (bbd0, 1) + " / "
                     + fmt (bbd1, 1) + " dB (500 Hz " + fmt (bbd0low, 1) + "), Digital " + fmt (dig0, 1) + " / " + fmt (dig1, 1)
                     + " dB (Alter 0 / 100 %)");
    }
    {
        // Flutter: schnelle Tonhöhenschwankung -> Seitenbänder um den Ton, Pegel bleibt
        auto sidebands = [&] (float fl, float& level)
        {
            auto dsp = fresh();
            auto s = clean (100.0f);
            s.flutter = fl;
            auto x = pbtest::sine (2000.0, 2.0, sr, 0.5f);
            run (*dsp, x, s);
            const int from = (int) sr, len = (int) sr;
            const float fund = pbtest::magnitudeAt (x, 2000.0, sr, 0, from, len) / std::sqrt (2.0f);
            const float total = pbtest::rms (x, from, len);
            level = pbtest::toDb (total);
            return pbtest::toDb (std::sqrt (juce::jmax (0.0f, total * total - fund * fund)) / fund);
        };
        float l0, l1;
        const float s0 = sidebands (0.0f, l0), s1 = sidebands (1.0f, l1);
        r.check (s0 < -80.0f && s1 > -30.0f && s1 < -3.0f && pbtest::near (l0, l1, 0.2f),
                 "Flutter 100 %: Seitenbänder um 2 kHz " + fmt (s1, 1) + " dB (aus: " + fmt (s0, 1) + " dB), Pegel gleich");
    }
    {
        // BBD gleitet wie Band
        auto dsp = fresh();
        auto s = clean (300.0f);
        s.mode = Delay2Dsp::TimeMode::bbd;
        auto x = pbtest::sine (500.0, 2.0, sr, 0.4f);
        const int half = (int) sr;
        juce::AudioBuffer<float> a (x.getArrayOfWritePointers(), 2, 0, half);
        run (*dsp, a, s);
        s.timeMs[0] = s.timeMs[1] = 450.0f;
        juce::AudioBuffer<float> b (x.getArrayOfWritePointers(), 2, half, x.getNumSamples() - half);
        run (*dsp, b, s);
        const int len = (int) (0.1 * sr);
        const float share = pbtest::magnitudeAt (x, 500.0, sr, 0, half, len) / std::sqrt (2.0f) / pbtest::rms (x, half, len);
        r.check (share < 0.8f && pbtest::maxStep (x, 0) < 0.05f, "BBD gleitet beim Zeitwechsel wie Band (" + fmt (share * 100.0f, 1)
                                                                  + " % bei 500 Hz), ohne Knackser");
    }

    // --- neue Regler schalten ohne Knackser ------------------------------------------------------
    {
        auto dsp = fresh();
        auto s = clean (300.0f);
        s.mix = 0.5f;
        s.feedback = 0.5f;
        auto x = pbtest::sine (200.0, 8.0, sr, 0.4f);
        constexpr int parts = 10;
        const int seg = x.getNumSamples() / parts;
        for (int k = 0; k < parts; ++k)
        {
            s.bandType = (Delay2Dsp::BandType) (k % 4);
            s.bandGainDb = 9.0f;
            s.bandHz = 400.0f;
            s.lowCutSteep = k % 2 == 0;
            s.highCutSteep = k % 3 == 0;
            s.lowCutHz = 60.0f;
            s.highCutHz = 3000.0f;
            s.resonance = k == 4 ? 3.0f : 0.7071f;
            s.lofi = k == 5 ? 0.15f : 0.0f;   // mehr Lo-Fi ist absichtlich stufig
            s.diffuse = k == 6 ? 1.0f : 0.0f;
            s.width = k == 7 ? 0.0f : (k == 8 ? 2.0f : 1.0f);
            s.offsetMs = k == 3 ? 20.0f : 6.0f;
            s.mode = k >= 5 ? Delay2Dsp::TimeMode::digital : (k == 2 || k == 3 ? Delay2Dsp::TimeMode::bbd : Delay2Dsp::TimeMode::tape);
            s.age = k == 3 ? 0.7f : (k == 8 ? 0.5f : 0.0f);
            s.flutter = k == 4 ? 1.0f : 0.0f;
            s.timeMs[0] = s.timeMs[1] = k == 9 ? 500.0f : 300.0f;
            juce::AudioBuffer<float> view (x.getArrayOfWritePointers(), 2, k * seg, seg);
            run (*dsp, view, s);
        }
        const float step = juce::jmax (pbtest::maxStep (x, 0), pbtest::maxStep (x, 1));
        r.check (step < 0.1f && pbtest::allFinite (x), "Band-Typ, Flanke, Resonanz, Lo-Fi, Diffuse, Breite, Versatz, Modus schalten ohne "
                                                       "Knackser (größter Schritt " + fmt (step, 3) + ", Grenze 0,1)");
    }

    return r.finish();
}
