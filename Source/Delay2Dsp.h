#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>
#include <array>
#include "Svf.h"

/** DSP von PB Delay 2: zwei Delay-Linien (L/R) mit Feedback und Cross-Feedback, Filter (Low/High Cut mit Resonanz
    und Flanke, dazu ein Band), Lo-Fi, Diffuse, Sättigung und Pitch im Rückkopplungsweg, LFO auf Zeit (Band-Wobble)
    und Filter, Ping-Pong, Ducking, Freeze, Stereobreite.

    Signalweg je Seite:
      Eingang + Rückkopplung -> Low Cut -> High Cut -> Band -> Lo-Fi -> Diffuse -> Drive -> Delay-Linie -> Ausgang
    Die Rückkopplung nimmt das Echo beider Linien (Feedback + Cross), optional um die Tonhöhe verschoben.
    Damit ist schon das erste Echo gefärbt, jede weitere Wiederholung etwas mehr.

    Ohne Latenz. Alle Regler geglättet. Zeitänderungen: "Band" gleitet (Tonhöhe ändert sich kurz),
    "Digital" blendet zwischen alter und neuer Zeit über (Tonhöhe bleibt). */
class Delay2Dsp
{
public:
    enum class BandType { off = 0, peak, bandpass, notch };
    /** Band und BBD gleiten bei Zeitwechsel (Tonhöhe ändert sich kurz), Digital blendet über.
        Färbung je Modus über "age": Band verliert Höhen und sättigt, BBD ist dunkler (24 dB) und wird mit
        Alter noch dunkler, Digital bekommt mit Alter weniger Bits und Bandbreite. */
    enum class TimeMode { tape = 0, bbd, digital };

    struct Settings
    {
        float timeMs[2] = { 375.0f, 375.0f };   // freie Zeit L/R (gilt bei division == 0)
        int division[2] = { 0, 0 };             // 0 = frei, sonst Notenwert aus divisionNames()
        bool link = true;                       // R folgt L
        float offsetMs = 0.0f;                  // Versatz der rechten Seite (Stereo), -50..+50 ms
        double bpm = 120.0;                     // Songtempo (Host)
        TimeMode mode = TimeMode::tape;

        float feedback = 0.4f;     // 0..1: Echo zurück in dieselbe Linie
        float cross = 0.0f;        // 0..1: Echo in die andere Linie
        bool pingPong = false;     // Eingang links hinein, Echos wechseln die Seite

        float lowCutHz = 10.0f;    // Hochpass im Feedbackweg, <= lowCutOffHz = aus
        float highCutHz = 22000.0f;// Tiefpass im Feedbackweg, >= highCutOffHz = aus
        bool lowCutSteep = false;  // 24 statt 12 dB/Okt.
        bool highCutSteep = false;
        float resonance = 0.7071f; // Güte der Cuts (0,7071 = ohne Überhöhung)
        BandType bandType = BandType::off;
        float bandHz = 1000.0f, bandGainDb = 0.0f, bandQ = 1.0f;

        float lofi = 0.0f;         // 0..1: Abtastrate und Bittiefe sinken
        float diffuse = 0.0f;      // 0..1: Echos verschmieren (Allpass-Kette)
        float drive = 0.0f;        // 0..1 Sättigung
        float pitch = 0.0f;        // Halbtöne je Wiederholung, -12..+12

        float modRate = 0.5f;      // LFO in Hz
        float age = 0.0f;          // 0..1: Alter (Färbung je Modus), 0 bei Band = neutral
        float modTime = 0.0f;      // 0..1: Wow, langsame Zeit-Modulation mit modRate (bis +-5 ms)
        float flutter = 0.0f;      // 0..1: Flutter, schnelle unruhige Zeit-Modulation (bis +-0,06 ms)
        float modFilter = 0.0f;    // 0..1: Filter-Modulation (bis +-2 Oktaven)

        float duck = 0.0f;         // 0..1: Echo wird leiser, solange der Eingang spielt
        bool freeze = false;       // hält den Inhalt der Linien, Eingang wird nicht mehr aufgenommen
        float width = 1.0f;        // Stereobreite des Echos, 0 (mono) .. 2
        float mix = 0.35f;         // 0..1
        bool legacyMix = false;    // Mischung wie 1.0 (bei 50 % beide voll) - für alte Projekte
        float outputDb = 0.0f;
    };

    static constexpr float minDelayMs = 1.0f, maxDelayMs = 4000.0f, maxOffsetMs = 50.0f;
    static constexpr float maxModMs = 5.0f, maxFlutterMs = 0.06f;   // Flutter: bis etwa 0,3 % Tonhöhe
    static constexpr float lowCutOffHz = 10.5f, highCutOffHz = 21900.0f;
    static constexpr double shifterWindowMs = 40.0;
    static constexpr double maxGlide = 2.0;        // Band: Zeitänderung höchstens 2 Samples je Sample
    static constexpr double digitalFadeMs = 60.0;  // Digital: Überblendzeit

    static juce::StringArray divisionNames();
    static double divisionBeats (int index);

    /** Wirksame Echozeit der Seite (0 = L, 1 = R) in ms, beachtet Link, Tempo und Versatz. */
    static float effectiveTimeMs (const Settings&, int side);

    /** Wirksame Rückkopplung: a = in dieselbe Linie, b = in die andere (Ping-Pong tauscht, Summe <= 1). */
    static void loopGains (float feedback, float cross, float pingPong, float& a, float& b);

    /** Trocken- und Echo-Pegel für Mix (gleichleistend; legacy: wie 1.0). */
    static void mixGains (float mix, bool legacy, float& dry, float& wet);

    /** Filter im Feedbackweg (eine Seite). Auch für die Anzeige: response() rechnet mit denselben Formeln. */
    struct FilterSet
    {
        Svf lc12, lc24a, lc24b, hc12, hc24a, hc24b, band;

        void set (float lowHz, float highHz, float resonance, BandType, float bandHz, float bandGainDb, float bandQ, double sr);
        void reset();
        /** Mischfaktoren: an/aus der Cuts, Flanke (0 = 12, 1 = 24 dB), Band an/aus. */
        float process (float x, float lcOn, float lcSteep, float hcOn, float hcSteep, float bandOn);
        double magnitude (double hz, double sr, bool lcOn, bool lcSteep, bool hcOn, bool hcSteep, bool bandOn) const;
    };

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    /** Verarbeitet den Block an Ort und Stelle (1 oder 2 Kanäle). */
    void process (juce::AudioBuffer<float>&, const Settings&);

private:
    struct Shifter
    {
        std::vector<float> buf;
        int mask = 0, pos = 0;
        double phase = 0.0, window = 1.0;
        void prepare (double sr);
        void reset();
        float process (float x, double ratio);
    };

    struct Allpass
    {
        std::vector<float> buf;
        int pos = 0;
        float process (float x, float g);
    };

    /** Lesekopf einer Linie: a = aktuelle Verzögerung, beim Überblenden (Digital) auf b. */
    struct Head
    {
        double a = 0.0, b = 0.0, x = 0.0;
        bool fading = false;
    };

    double sampleRate = 44100.0;
    std::vector<float> line[2];
    int mask = 0, writePos = 0;
    Head head[2];
    double delayCoef = 0.0, fadeInc = 0.0, lfoPhase = 0.0;
    bool firstBlock = true;
    int filterCountdown = 0;
    float envelope = 0.0f, envAttack = 0.0f, envRelease = 0.0f;
    FilterSet filters[2];
    BandType activeBand = BandType::off;
    Shifter shifter[2];
    Allpass diffusers[2][4];
    float lofiHeld[2] = {}, lofiPhase[2] = {};
    Svf ageLp[2], ageLpA[2], ageLpB[2];    // Färbung je Modus: 12 dB (Band/Digital) bzw. 24 dB (BBD)
    double flutterPhase[2] = { 0.0, 0.37 };
    float flutterNoise[2] = {};
    juce::Random flutterRandom { 1234 };

    juce::SmoothedValue<float> feedback { 0.0f }, cross { 0.0f }, pingPong { 0.0f }, drive { 0.0f },
                               shiftOn { 0.0f }, modTime { 0.0f }, modFilter { 0.0f }, duck { 0.0f },
                               freeze { 0.0f }, lowCutOn { 0.0f }, highCutOn { 0.0f }, lowSteep { 0.0f }, highSteep { 0.0f },
                               bandOn { 0.0f }, bandGain { 0.0f }, lofi { 0.0f }, diffuse { 0.0f }, width { 1.0f },
                               dryGain { 1.0f }, wetGain { 0.0f }, flutter { 0.0f }, ageOn { 0.0f }, ageSteep { 0.0f },
                               ageSat { 0.0f }, ageBits { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> lowCutHz { 20.0f }, highCutHz { 20000.0f },
        resonance { 0.7071f }, bandHz { 1000.0f }, bandQ { 1.0f }, shiftRatio { 1.0f }, outGain { 1.0f }, ageHz { 20000.0f };

    std::array<juce::SmoothedValue<float>*, 25> linear() noexcept;
    std::array<juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative>*, 8> multiplicative() noexcept;
};
