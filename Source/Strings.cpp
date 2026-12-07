// FH Delay 2: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: PB Kit\I18N.md.
// Preset-Namen: Schlüssel = bisheriger deutscher Name (steht so in gespeicherten Projekten), nie ändern.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter
        { "param.timeL",     "Time L",          "Zeit L" },
        { "param.divL",      "Division L",      "Takt L" },
        { "param.timeR",     "Time R",          "Zeit R" },
        { "param.divR",      "Division R",      "Takt R" },
        { "param.link",      "Link",            "Link" },
        { "param.feedback",  "Feedback",        "Feedback" },
        { "param.cross",     "Cross",           "Cross" },
        { "param.pingpong",  "Ping-Pong",       "Ping-Pong" },
        { "param.lowcut",    "Low Cut",         "Low Cut" },
        { "param.highcut",   "High Cut",        "High Cut" },
        { "param.drive",     "Drive",           "Drive" },
        { "param.pitch",     "Pitch",           "Pitch" },
        { "param.modrate",   "Rate",            "Rate" },
        { "param.modtime",   "Wow",             "Wow" },
        { "param.modfilter", "Filter Mod",      "Filter-Mod" },
        { "param.duck",      "Duck",            "Duck" },
        { "param.freeze",    "Freeze",          "Freeze" },
        { "param.mix",       "Mix",             "Mix" },
        { "param.output",    "Output",          "Output" },
        { "param.offset",    "Spread",          "Spread" },
        { "param.mode",      "Mode",            "Modus" },
        { "param.age",       "Age",             "Alter" },
        { "param.flutter",   "Flutter",         "Flutter" },
        { "param.lcslope",   "Low Cut Slope",   "Low-Cut-Flanke" },
        { "param.hcslope",   "High Cut Slope",  "High-Cut-Flanke" },
        { "param.reso",      "Resonance",       "Resonanz" },
        { "param.bandtype",  "Band",            "Band" },
        { "param.bandfreq",  "Band Freq",       "Band Frequenz" },
        { "param.bandgain",  "Band Gain",       "Band Gain" },
        { "param.bandq",     "Band Q",          "Band Q" },
        { "param.lofi",      "Lo-Fi",           "Lo-Fi" },
        { "param.diffuse",   "Diffuse",         "Diffuse" },
        { "param.width",     "Width",           "Breite" },
        { "param.mixlock",   "Lock Mix",        "Mix sperren" },

        // Auswahl (Reihenfolge steht im Code; Notenwerte sind in beiden Sprachen gleich)
        { "choice.division.free",     "Free",     "Frei" },
        { "choice.mode.tape",         "Tape",     "Band" },
        { "choice.mode.bbd",          "BBD",      "BBD" },
        { "choice.mode.digital",      "Digital",  "Digital" },
        { "choice.bandtype.off",      "Band Off", "Band aus" },
        { "choice.bandtype.bell",     "Bell",     "Glocke" },
        { "choice.bandtype.bandpass", "Bandpass", "Bandpass" },
        { "choice.bandtype.notch",    "Notch",    "Kerbe" },

        // Anzeige (Profi-Linie, ProEditor.h)
        { "label.left",         "L",          "L" },
        { "label.right",        "R",          "R" },
        { "label.lc",           "LC",         "LC" },
        { "label.hc",           "HC",         "HC" },
        { "hint.delay",         "Drag the cut points in the filter · Freeze holds the current echoes",
                                "Cut-Punkte im Filter ziehen · Freeze hält die aktuellen Echos" },

        // Gruppen
        { "section.delayL",     "Delay L",    "Delay L" },
        { "section.delayR",     "Delay R",    "Delay R" },
        { "section.filter",     "Filter",     "Filter" },
        { "section.character",  "Character",  "Charakter" },
        { "section.modulation", "Modulation", "Modulation" },

        // Tooltips
        { "tip.filter",   "Filter in the feedback path: drag low cut, high cut and band (double-click = default, mouse wheel on the band = Q); "
                          "choose the band type with the arrows below the curve",
                          "Filter im Feedbackweg: Low Cut, High Cut und Band ziehen (Doppelklick = Standard, Mausrad am Band = Güte); "
                          "die Bandart unter der Kurve mit den Pfeilen wählen" },
        { "tip.echoes",   "Echoes over time: left side up, right side down, height = level after feedback and cross",
                          "Echos über die Zeit: linke Seite nach oben, rechte nach unten, Höhe = Pegel nach Feedback und Cross" },
        { "tip.freeze",   "Holds the current echoes, the input is no longer recorded",
                          "Hält die aktuellen Echos, der Eingang wird nicht mehr aufgenommen" },
        { "tip.mixlock",  "Keeps Mix when loading presets",
                          "Mix bleibt beim Laden von Presets erhalten" },
        { "tip.link",     "R follows time and division of L (Spread still applies)",
                          "R übernimmt Zeit und Takt von L (Spread gilt weiter)" },
        { "tip.pingpong", "Input enters on the left, echoes bounce between the sides",
                          "Eingang links hinein, Echos springen zwischen den Seiten" },
        { "tip.mode",     "Tape and BBD glide when the time changes (pitch bends briefly), Digital crossfades. "
                          "Age colours each mode: Tape loses highs and saturates, BBD gets darker, Digital grittier.",
                          "Band und BBD gleiten beim Zeitwechsel (Tonhöhe ändert sich kurz), Digital blendet über. "
                          "Alter färbt je Modus: Band verliert Höhen und sättigt, BBD wird dunkler, Digital gröber." },
        { "tip.offset",   "Offset of the right side - makes the echo wider",
                          "Versatz der rechten Seite - macht das Echo breiter" },
        { "tip.wow",      "Wow: slow wobble at the speed of Rate",
                          "Wow: langsames Leiern im Takt von Rate" },
        { "tip.flutter",  "Flutter: fast, restless fluttering like a tape transport",
                          "Flutter: schnelles, unruhiges Flattern wie ein Bandlaufwerk" },

        // Werks-Presets (Kategorien Gesang, Gitarre, Kreativ kommen aus dem Kit)
        { "Verdoppler",                  "Doubler",                     "Verdoppler" },
        { "Slapback Gesang",             "Slapback Vocals",             "Slapback Gesang" },
        { "Rockabilly-Echo",             "Rockabilly Echo",             "Rockabilly-Echo" },
        { "Gesang Achtel",               "Vocal Eighths",               "Gesang Achtel" },
        { "Gesang punktiert Ping-Pong",  "Vocal Dotted Ping-Pong",      "Gesang punktiert Ping-Pong" },
        { "Gesang Viertel weich",        "Vocal Quarters Soft",         "Gesang Viertel weich" },
        { "Gitarre BBD warm",            "Guitar BBD Warm",             "Gitarre BBD warm" },
        { "Gitarre Bandecho",            "Guitar Tape Echo",            "Gitarre Bandecho" },
        { "Synth Stereo-Achtel",         "Synth Stereo Eighths",        "Synth Stereo-Achtel" },
        { "Synth Ping-Pong Sechzehntel", "Synth Ping-Pong Sixteenths",  "Synth Ping-Pong Sechzehntel" },
        { "Lo-Fi Kassette",              "Lo-Fi Cassette",              "Lo-Fi Kassette" },
        { "Oktav-Kaskade",               "Octave Cascade",              "Oktav-Kaskade" },
        { "Diffuse Wolke",               "Diffuse Cloud",               "Diffuse Wolke" },
        { "Dub-Rückkopplung",            "Dub Feedback",                "Dub-Rückkopplung" },
    };
    return table;
}
