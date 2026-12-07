#include "PbPlugin.h"
#include "Delay2Dsp.h"
#include "ProEditor.h"

using namespace juce;

namespace
{

    constexpr float lowCutMin = 10.0f, lowCutMax = 5000.0f, highCutMin = 500.0f, highCutMax = 22000.0f;
    constexpr float bandGainRange = 18.0f;
    constexpr float defaultOffsetMs = 6.0f;   // leichter L/R-Versatz: Echo klingt stereo

    // Zustand: "mixLaw" fehlt in Projekten aus 1.0 -> dort Mischung und Versatz wie 1.0
    const Identifier mixLawProperty ("mixLaw");

    StringArray modeNames() { return { "choice.mode.tape", "choice.mode.bbd", "choice.mode.digital" }; }

    String hzText (float v)
    {
        return v >= 1000.0f ? String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : String (roundToInt (v)) + " Hz";
    }

    /** Filter-Frequenz, logarithmisch; am Ende des Bereichs "Aus". */
    std::unique_ptr<AudioParameterFloat> cutParam (const String& id, const String& name, float min, float max, float def,
                                                   bool offAtMin)
    {
        NormalisableRange<float> range (min, max);
        range.setSkewForCentre (std::sqrt (min * max));
        return std::make_unique<pb::Translated<AudioParameterFloat>> (
            ParameterID { id, 1 }, name, range, def,
            AudioParameterFloatAttributes()
                .withLabel ("Hz")
                .withStringFromValueFunction ([offAtMin] (float v, int)
                {
                    const bool off = offAtMin ? v <= Delay2Dsp::lowCutOffHz : v >= Delay2Dsp::highCutOffHz;
                    return off ? pb::tr ("kit.off") : hzText (v);
                })
                .withValueFromStringFunction ([offAtMin, min, max] (const String& s)
                {
                    if (s.trim().equalsIgnoreCase (pb::i18n::lookup ("kit.off", pb::Language::german)) || s.trim().equalsIgnoreCase (pb::i18n::lookup ("kit.off", pb::Language::english)))
                        return offAtMin ? min : max;
                    const float v = s.getFloatValue();
                    return s.containsIgnoreCase ("k") ? v * 1000.0f : v;
                }));
    }

    //==============================================================================
    Delay2Dsp::Settings readSettings (const pb::Processor& p, double bpm, bool legacyMix)
    {
        Delay2Dsp::Settings s;
        s.timeMs[0] = p.param ("timeL");
        s.timeMs[1] = p.param ("timeR");
        s.division[0] = (int) p.param ("divL");
        s.division[1] = (int) p.param ("divR");
        s.link = p.param ("link") > 0.5f;
        s.offsetMs = p.param ("offset");
        s.bpm = bpm;
        s.mode = (Delay2Dsp::TimeMode) jlimit (0, 2, (int) p.param ("mode"));
        s.age = p.param ("age");
        s.flutter = p.param ("flutter");
        s.feedback = p.param ("feedback") / 100.0f;
        s.cross = p.param ("cross") / 100.0f;
        s.pingPong = p.param ("pingpong") > 0.5f;
        s.lowCutHz = p.param ("lowcut");
        s.highCutHz = p.param ("highcut");
        s.lowCutSteep = p.param ("lcslope") > 0.5f;
        s.highCutSteep = p.param ("hcslope") > 0.5f;
        s.resonance = p.param ("reso");
        s.bandType = (Delay2Dsp::BandType) jlimit (0, 3, (int) p.param ("bandtype"));
        s.bandHz = p.param ("bandfreq");
        s.bandGainDb = p.param ("bandgain");
        s.bandQ = p.param ("bandq");
        s.lofi = p.param ("lofi");
        s.diffuse = p.param ("diffuse");
        s.drive = p.param ("drive");
        s.pitch = p.param ("pitch");
        s.modRate = p.param ("modrate");
        s.modTime = p.param ("modtime");
        s.modFilter = p.param ("modfilter");
        s.duck = p.param ("duck");
        s.freeze = p.param ("freeze") > 0.5f;
        s.width = p.param ("width") / 100.0f;
        s.mix = p.param ("mix");
        s.legacyMix = legacyMix;
        s.outputDb = p.param ("output");
        return s;
    }

}

/** FH Delay 2: zwei Delays (L/R) mit Feedback, Cross, Filter, Lo-Fi, Diffuse, Sättigung, Pitch, Modulation,
    Ping-Pong, Duck, Freeze, Breite. */
class Delay2Processor : public pb::Processor
{
public:
    Delay2Processor() : pb::Processor (createLayout())
    {
        params.state.setProperty (mixLawProperty, 1, nullptr);
    }

    static pb::Layout createLayout()
    {
        const auto divisions = Delay2Dsp::divisionNames();
        pb::Layout layout;
        // 1.0
        layout.add (pb::msParam ("timeL", "param.timeL", Delay2Dsp::minDelayMs, Delay2Dsp::maxDelayMs, 375.0f));
        layout.add (pb::choiceParam ("divL", "param.divL", divisions, 0));
        layout.add (pb::msParam ("timeR", "param.timeR", Delay2Dsp::minDelayMs, Delay2Dsp::maxDelayMs, 500.0f));
        layout.add (pb::choiceParam ("divR", "param.divR", divisions, 0));
        layout.add (pb::boolParam ("link", "param.link", true));
        layout.add (pb::floatParam ("feedback", "param.feedback", 0.0f, 100.0f, 40.0f, "%", 0.0f, 0));
        layout.add (pb::floatParam ("cross", "param.cross", 0.0f, 100.0f, 0.0f, "%", 0.0f, 0));
        layout.add (pb::boolParam ("pingpong", "param.pingpong", false));
        layout.add (cutParam ("lowcut", "param.lowcut", lowCutMin, lowCutMax, 80.0f, true));
        layout.add (cutParam ("highcut", "param.highcut", highCutMin, highCutMax, 8000.0f, false));
        layout.add (pb::percentParam ("drive", "param.drive", 0.0f));
        layout.add (pb::floatParam ("pitch", "param.pitch", -12.0f, 12.0f, 0.0f, "st", 0.0f, 1));
        layout.add (pb::floatParam ("modrate", "param.modrate", 0.05f, 10.0f, 0.6f, "Hz", 1.0f, 2));
        layout.add (pb::percentParam ("modtime", "param.modtime", 0.0f));          // ID bleibt (in 1.0 "Wobble")
        layout.add (pb::percentParam ("modfilter", "param.modfilter", 0.0f));
        layout.add (pb::percentParam ("duck", "param.duck", 0.0f));
        layout.add (pb::boolParam ("freeze", "param.freeze", false));
        layout.add (pb::percentParam ("mix", "param.mix", 0.35f));
        layout.add (pb::dbParam ("output", "param.output", -24.0f, 12.0f, 0.0f));
        // 1.1 (Standardwerte klanglich neutral - außer Versatz, der für alte Projekte auf 0 gesetzt wird)
        layout.add (pb::floatParam ("offset", "param.offset", -Delay2Dsp::maxOffsetMs, Delay2Dsp::maxOffsetMs, defaultOffsetMs, "ms", 0.0f, 1));
        layout.add (pb::choiceParam ("mode", "param.mode", modeNames(), 0));
        layout.add (pb::percentParam ("age", "param.age", 0.0f));
        layout.add (pb::percentParam ("flutter", "param.flutter", 0.0f));
        layout.add (pb::choiceParam ("lcslope", "param.lcslope", { "12 dB", "24 dB" }, 0));
        layout.add (pb::choiceParam ("hcslope", "param.hcslope", { "12 dB", "24 dB" }, 0));
        layout.add (pb::floatParam ("reso", "param.reso", 0.5f, 10.0f, 0.7071f, {}, 2.0f, 2));
        layout.add (pb::choiceParam ("bandtype", "param.bandtype", { "choice.bandtype.off", "choice.bandtype.bell", "choice.bandtype.bandpass", "choice.bandtype.notch" }, 0));
        layout.add (pb::hzParam ("bandfreq", "param.bandfreq", 20.0f, 20000.0f, 1000.0f));
        layout.add (pb::dbParam ("bandgain", "param.bandgain", -bandGainRange, bandGainRange, 0.0f));
        layout.add (pb::floatParam ("bandq", "param.bandq", 0.2f, 10.0f, 1.0f, {}, 1.5f, 2));
        layout.add (pb::percentParam ("lofi", "param.lofi", 0.0f));
        layout.add (pb::percentParam ("diffuse", "param.diffuse", 0.0f));
        layout.add (pb::floatParam ("width", "param.width", 0.0f, 200.0f, 100.0f, "%", 100.0f, 0));
        layout.add (pb::boolParam ("mixlock", "param.mixlock", false));
        return layout;
    }

    StringArray getEditorParameters() const override { return {}; }   // eigener Editor (createEditor)
    // Akzent der Profi-Linie (palette.json): FH Delay 2
    Colour getPluginColour() const override { return pb::pro::accentFor ("Delay 2").dark; }

    // Werks-Presets: je Kategorie von zurückhaltend bis extrem. Nur Abweichungen vom Standard
    // (Band-Modus, 375 ms frei, Link, Spread 6 ms, Feedback 40 %, Low Cut 80 Hz, High Cut 8 kHz, Mix 35 %).
    // Modus: 0 = Band, 1 = BBD, 2 = Digital. Takt: 4 = 1/16, 7 = 1/8, 8 = 1/8., 10 = 1/4. Bandart 2 = Bandpass.
    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "Slapback", "Verdoppler",            { { "mode", 2 }, { "timeL", 25 }, { "offset", 12 }, { "feedback", 0 }, { "modtime", 15 }, { "modrate", 0.8f }, { "width", 150 }, { "mix", 30 } } },
            { "Slapback", "Slapback Gesang",       { { "mode", 2 }, { "timeL", 90 }, { "feedback", 5 }, { "lowcut", 200 }, { "highcut", 6000 }, { "mix", 20 } } },
            { "Slapback", "Rockabilly-Echo",       { { "mode", 0 }, { "timeL", 120 }, { "feedback", 15 }, { "age", 40 }, { "drive", 20 }, { "highcut", 5000 }, { "mix", 30 } } },

            { "Gesang", "Gesang Achtel",           { { "divL", 7 }, { "feedback", 25 }, { "lowcut", 250 }, { "highcut", 5000 }, { "duck", 50 }, { "mix", 18 } } },
            { "Gesang", "Gesang punktiert Ping-Pong", { { "divL", 8 }, { "pingpong", 1 }, { "feedback", 35 }, { "lowcut", 200 }, { "highcut", 6000 }, { "duck", 40 }, { "mix", 20 } } },
            { "Gesang", "Gesang Viertel weich",    { { "divL", 10 }, { "feedback", 45 }, { "diffuse", 50 }, { "lowcut", 200 }, { "duck", 60 }, { "mix", 22 } } },

            { "Gitarre", "Gitarre BBD warm",       { { "mode", 1 }, { "timeL", 420 }, { "feedback", 45 }, { "modtime", 20 }, { "modrate", 0.5f }, { "highcut", 3500 }, { "mix", 30 } } },
            { "Gitarre", "Gitarre Bandecho",       { { "mode", 0 }, { "divL", 8 }, { "feedback", 40 }, { "age", 50 }, { "flutter", 30 }, { "drive", 25 }, { "highcut", 4500 }, { "mix", 30 } } },

            { "Synth", "Synth Stereo-Achtel",      { { "link", 0 }, { "divL", 7 }, { "divR", 8 }, { "feedback", 45 }, { "width", 140 }, { "mix", 30 } } },
            { "Synth", "Synth Ping-Pong Sechzehntel", { { "mode", 2 }, { "divL", 4 }, { "pingpong", 1 }, { "feedback", 50 }, { "mix", 25 } } },

            { "Kreativ", "Lo-Fi Kassette",         { { "mode", 0 }, { "divL", 7 }, { "feedback", 40 }, { "lofi", 60 }, { "age", 80 }, { "flutter", 60 }, { "highcut", 3000 }, { "mix", 35 } } },
            { "Kreativ", "Oktav-Kaskade",          { { "divL", 10 }, { "feedback", 55 }, { "pitch", 12 }, { "diffuse", 30 }, { "mix", 30 } } },
            { "Kreativ", "Diffuse Wolke",          { { "divL", 10 }, { "feedback", 70 }, { "diffuse", 90 }, { "modtime", 30 }, { "width", 160 }, { "mix", 40 } } },
            { "Kreativ", "Dub-Rückkopplung",   { { "mode", 0 }, { "divL", 10 }, { "feedback", 85 }, { "drive", 40 }, { "age", 50 }, { "bandtype", 2 }, { "bandfreq", 1200 }, { "bandq", 1.5f },
                                                     { "lowcut", 150 }, { "highcut", 3500 }, { "mix", 40 } } },
        };
    }
    // Editor der FH Profi-Linie (Source/ProEditor.h)
    AudioProcessorEditor* createEditor() override
    {
        return new d2ui::Editor (*this, [this] { return readSettings (*this, bpm.load(), legacyMix.load()); },
                                 [this] { return bpm.load(); });
    }

    void setStateInformation (const void* data, int sizeInBytes) override
    {
        // Mix sperren: Mix (und die Sperre) bleiben beim Laden eines Zustands/Presets erhalten
        auto* mixParam = params.getParameter ("mix");
        auto* lockParam = params.getParameter ("mixlock");
        const bool locked = lockParam->getValue() > 0.5f;
        const float lockedMix = mixParam->getValue();

        const auto xml = getXmlFromBinary (data, sizeInBytes);
        const bool fromVersion10 = xml != nullptr && xml->hasTagName (params.state.getType()) && ! xml->hasAttribute (mixLawProperty.toString());

        pb::Processor::setStateInformation (data, sizeInBytes);

        if (fromVersion10)
        {
            // Projekt aus 1.0: klingt wie damals (Mischung bei 50 % beide voll, kein L/R-Versatz)
            params.state.setProperty (mixLawProperty, 0, nullptr);
            auto* off = params.getParameter ("offset");
            off->setValueNotifyingHost (off->convertTo0to1 (0.0f));
        }
        else if (! params.state.hasProperty (mixLawProperty))
        {
            params.state.setProperty (mixLawProperty, 1, nullptr);
        }
        legacyMix.store ((int) params.state.getProperty (mixLawProperty) == 0);

        if (locked)
        {
            mixParam->setValueNotifyingHost (lockedMix);
            lockParam->setValueNotifyingHost (1.0f);
        }
    }

    double getTailLengthSeconds() const override
    {
        if (param ("freeze") > 0.5f)
            return 60.0;
        const auto s = readSettings (*this, bpm.load(), legacyMix.load());
        float a, b;
        Delay2Dsp::loopGains (s.feedback, s.cross, s.pingPong ? 1.0f : 0.0f, a, b);
        const double g = jlimit (0.0, 0.999, (double) (a + b));
        const double t = jmax (Delay2Dsp::effectiveTimeMs (s, 0), Delay2Dsp::effectiveTimeMs (s, 1)) / 1000.0;
        const double extra = s.diffuse * 0.05;
        return g <= 0.001 ? t + extra : jmin (60.0, t * (1.0 + std::log (0.001) / std::log (g)) + extra);
    }

    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
    }

    void resetDsp() override { dsp.reset(); }

    void processDsp (AudioBuffer<float>& buffer) override
    {
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto b = pos->getBpm())
                    bpm.store (*b);

        dsp.process (buffer, readSettings (*this, bpm.load(), legacyMix.load()));
    }

private:
    Delay2Dsp dsp;
    std::atomic<double> bpm { 120.0 };
    std::atomic<bool> legacyMix { false };
};

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Delay2Processor(); }
