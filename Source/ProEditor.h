#pragma once

// FH Delay 2 im Look der FH Profi-Linie (kit/FhPro.h). Vorlage: profi-linie-handoff, Abschnitt "FH Delay 2",
// mockups/quelle/Delay2.dc.html (Maße in Design-Pixeln des Inhalts 960 x 520).
//
//   oben links  Echo-Zeitstrahl: L nach oben, R nach unten, Höhe = Pegel nach Feedback/Cross, gestrichelte
//               Abklingkurve, durchlaufender Abspielkopf ("Tape"), Zeiten L/R, Modus und Tempo
//   oben rechts Filter im Feedbackweg: Kurve, Low-Cut-/High-Cut-/Band-Griff (waagerecht ziehen, Band-Gain senkrecht,
//               Mausrad am Band = Q), Bandart per Pfeilen
//   unten       Konsole: Time L und Time R als Ring (R bei Link abgedunkelt), Takt-Felder, LINK/PING-PONG, Spread,
//               Feedback, Cross, FREEZE, Duck, LOCK MIX, Mix, Width, Output; Reiter Filter / Character / Modulation

#include "FhPro.h"
#include "Delay2Dsp.h"
#include <functional>
#include <vector>

namespace d2ui
{
    namespace pro = pb::pro;

    inline juce::String signedValue (float v, int decimals, const juce::String& unit)
    {
        const auto sign = v > 0.05f ? juce::String ("+") : v < -0.05f ? juce::String ("-") : juce::String();
        return pro::fmt::realMinus (sign + pro::fmt::number (std::abs (v), decimals) + " " + unit);
    }

    //==============================================================================
    /** Feld "L ‹ Free ›": Beschriftung, Pfeile schalten eine Stufe weiter (rundum), Klick auf den Wert öffnet die Liste. */
    class StepField : public juce::Component,
                      public juce::SettableTooltipClient,
                      private juce::AudioProcessorParameter::Listener,
                      private juce::AsyncUpdater
    {
    public:
        StepField (juce::AudioProcessorValueTreeState& p, const juce::String& id, const juce::String& captionKey, float minValueW)
            : param (p, id), caption (captionKey), minW (minValueW)
        {
            if (param.get() != nullptr)
                param.get()->addListener (this);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        ~StepField() override
        {
            cancelPendingUpdate();
            if (param.get() != nullptr)
                param.get()->removeListener (this);
        }

        /** Eigener Text je Stufe (z.B. "Off" statt "Band Off"). */
        std::function<juce::String (int index, const juce::String& text)> format;

        void setTooltipKey (const juce::String& k)   { pb::setTooltipKey (*this, k); }

        void setActive (bool a)
        {
            setAlpha (a ? 1.0f : 0.4f);
            setInterceptsMouseClicks (a, a);
        }

        juce::Point<int> preferredSize() const
        {
            return { (int) std::ceil (captionW() + 6.0f + 18.0f + 2.0f + valueW() + 2.0f + 18.0f), 22 };
        }

        void setTopCentre (int x, int top)
        {
            const auto s = preferredSize();
            setBounds (x - s.x / 2, top, s.x, s.y);
        }

        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto& T = look.tokens();
            auto b = getLocalBounds().toFloat();
            const float cw = captionW();
            pro::drawText (g, capText(), b.removeFromLeft (cw), capFont(), T.faint, juce::Justification::centredLeft);
            b.removeFromLeft (6.0f);
            const auto prev = b.removeFromLeft (18.0f);
            b.removeFromLeft (2.0f);
            const auto value = b.removeFromLeft (valueW()).reduced (0.5f);
            b.removeFromLeft (2.0f);
            const auto next = b.removeFromLeft (18.0f);

            const auto arrowFont = pro::font (14.0f, pro::Weight::regular);
            pro::drawText (g, juce::String::charToString ((juce::juce_wchar) 0x2039), prev, arrowFont, T.muted);
            pro::drawText (g, juce::String::charToString ((juce::juce_wchar) 0x203a), next, arrowFont, T.muted);

            g.setColour (open || (isMouseOver() && value.contains (getMouseXYRelative().toFloat())) ? T.ctrlHi : T.ctrl);
            g.fillRoundedRectangle (value, 10.5f);
            g.setColour (open ? look.acc() : T.line2);
            g.drawRoundedRectangle (value, 10.5f, 1.0f);
            pro::drawText (g, textFor (current()), value, valueFont(), T.text);
        }

        void mouseMove (const juce::MouseEvent&) override   { repaint(); }
        void mouseExit (const juce::MouseEvent&) override   { repaint(); }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! e.mouseWasClicked())
                return;
            const float x0 = captionW() + 6.0f;
            if (e.position.x < x0 + 18.0f)                       step (-1);
            else if (e.position.x > (float) getWidth() - 18.0f)   step (+1);
            else                                                  showList();
        }

    private:
        void parameterValueChanged (int, float) override  { triggerAsyncUpdate(); }
        void parameterGestureChanged (int, bool) override {}
        void handleAsyncUpdate() override                  { repaint(); }

        static juce::Font capFont()     { return pro::font (9.5f, pro::Weight::bold, 0.14f); }
        static juce::Font valueFont()   { return pro::font (11.5f, pro::Weight::bold); }
        juce::String capText() const    { return pro::upper (pb::tr (caption)); }
        float captionW() const          { return std::ceil (pro::textWidth (capFont(), capText())) + 1.0f; }
        int current() const             { return juce::roundToInt (param.plain()); }

        juce::String textFor (int i) const
        {
            const auto list = param.choices();
            const auto t = list[juce::jlimit (0, list.size() - 1, i)];
            return format ? format (i, t) : t;
        }

        float valueW() const
        {
            float w = minW;
            for (int i = 0; i < param.numChoices(); ++i)
                w = juce::jmax (w, std::ceil (pro::textWidth (valueFont(), textFor (i))) + 18.0f);
            return w;
        }

        void step (int d)
        {
            const int n = param.numChoices();
            if (n > 0)
                param.setOncePlain ((float) ((current() + d + n) % n));
        }

        void showList()
        {
            juce::PopupMenu menu;
            for (int i = 0; i < param.numChoices(); ++i)
                menu.addItem (i + 1, textFor (i), true, i == current());
            auto* lnf = dynamic_cast<pro::LookAndFeel*> (&getLookAndFeel());
            if (lnf != nullptr)
                menu.setLookAndFeel (lnf);
            open = true;
            repaint();
            auto options = lnf != nullptr ? lnf->menuOptions (*this) : juce::PopupMenu::Options().withTargetComponent (this);
            menu.showMenuAsync (options, [safe = juce::Component::SafePointer<StepField> (this)] (int result)
            {
                if (safe == nullptr)
                    return;
                safe->open = false;
                safe->repaint();
                if (result > 0)
                    safe->param.setOncePlain ((float) (result - 1));
            });
        }

        pro::ParamRef param;
        juce::String caption;
        float minW;
        bool open = false;
    };

    //==============================================================================
    /** Leucht-Schild wie im Mockup: klein 20 hoch (LINK, PING-PONG, LOCK MIX) oder groß 24 hoch (FREEZE). */
    class Tag : public juce::Component,
                public juce::SettableTooltipClient,
                private juce::AudioProcessorParameter::Listener,
                private juce::AsyncUpdater
    {
    public:
        Tag (juce::AudioProcessorValueTreeState& p, const juce::String& id, const juce::String& textKey, bool bigTag)
            : param (p, id), key (textKey), big (bigTag)
        {
            if (param.get() != nullptr)
                param.get()->addListener (this);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        ~Tag() override
        {
            cancelPendingUpdate();
            if (param.get() != nullptr)
                param.get()->removeListener (this);
        }

        void setTooltipKey (const juce::String& k)   { pb::setTooltipKey (*this, k); }

        juce::Point<int> preferredSize() const
        {
            return { (int) std::ceil (2.0f * pad() + 6.0f + 6.0f + pro::textWidth (textFont(), pro::upper (pb::tr (key)))) + 2,
                     big ? 24 : 20 };
        }

        void setTopCentre (int x, int top)
        {
            const auto s = preferredSize();
            setBounds (x - s.x / 2, top, s.x, s.y);
        }

        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto& T = look.tokens();
            const auto acc = look.acc();
            const bool on = param.value01() > 0.5f;
            const auto b = getLocalBounds().toFloat().reduced (0.5f);
            const float rr = b.getHeight() * 0.5f;
            if (on || isMouseOver())
            {
                g.setColour (on ? look.A (look.dark ? 0.16f : 0.12f) : T.ctrl);
                g.fillRoundedRectangle (b, rr);
            }
            g.setColour (on ? acc : T.line2);
            g.drawRoundedRectangle (b, rr, 1.0f);

            const auto dot = juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ b.getX() + pad() + 3.0f, b.getCentreY() });
            if (on)
            {
                juce::Path p;
                p.addEllipse (dot);
                juce::DropShadow (acc, 6, {}).drawForPath (g, p);
                g.setColour (acc);
                g.fillPath (p);
            }
            else
            {
                g.setColour (T.faint);
                g.drawEllipse (dot.reduced (0.75f), 1.5f);
            }
            pro::drawText (g, pro::upper (pb::tr (key)), b.withTrimmedLeft (pad() + 12.0f).withTrimmedRight (pad() - 2.0f), textFont(),
                           on ? (look.dark ? acc : look.mixAcc (juce::Colours::black, 0.25f)) : T.muted, juce::Justification::centredLeft);
        }

        void mouseEnter (const juce::MouseEvent&) override  { repaint(); }
        void mouseExit (const juce::MouseEvent&) override   { repaint(); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mouseWasClicked() && getLocalBounds().contains (e.getPosition()))
                param.setOnce01 (param.value01() > 0.5f ? 0.0f : 1.0f);
        }

    private:
        void parameterValueChanged (int, float) override  { triggerAsyncUpdate(); }
        void parameterGestureChanged (int, bool) override {}
        void handleAsyncUpdate() override                  { repaint(); }
        float pad() const                                  { return big ? 12.0f : 9.0f; }
        static juce::Font textFont()                       { return pro::font (10.0f, pro::Weight::bold, 0.14f); }

        pro::ParamRef param;
        juce::String key;
        bool big;
    };

    //==============================================================================
    /** Reiter links unten: Filter / Character / Modulation (senkrecht, Balken am aktiven). */
    class TabList : public juce::Component
    {
    public:
        TabList()                                  { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

        std::function<void (int)> onSelect;
        int selected = 0;
        juce::StringArray keys { "section.filter", "section.character", "section.modulation" };

        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto& T = look.tokens();
            for (int i = 0; i < keys.size(); ++i)
            {
                const bool on = i == selected;
                const float y = (float) i * 23.0f;
                if (on)
                {
                    g.setColour (look.acc());
                    g.fillRoundedRectangle ({ 0.0f, y + 4.0f, 3.0f, 12.0f }, 1.5f);
                }
                pro::drawText (g, pro::upper (pb::tr (keys[i])), { 11.0f, y, (float) getWidth() - 11.0f, 20.0f },
                               pro::font (10.5f, pro::Weight::bold, 0.16f), on ? (look.dark ? look.acc() : T.text) : T.faint,
                               juce::Justification::centredLeft);
            }
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! e.mouseWasClicked())
                return;
            const int i = juce::jlimit (0, keys.size() - 1, (int) (e.position.y / 23.0f));
            selected = i;
            repaint();
            if (onSelect)
                onSelect (i);
        }
    };

    //==============================================================================
    /** Flanke "LC 12 dB | 24 dB": Beschriftung links, Pillen rechts daneben. */
    class SlopeRow : public juce::Component
    {
    public:
        SlopeRow (juce::AudioProcessorValueTreeState& p, const juce::String& id, const juce::String& labelKey)
            : pills (p, id, 20, 7, 10.5f), key (labelKey)
        {
            addAndMakeVisible (pills);
        }

        void setTooltipKey (const juce::String& k)   { pills.setTooltipKey (k); }

        void resized() override
        {
            const auto s = pills.preferredSize();
            pills.setBounds ((int) std::ceil (labelW()) + 8, 0, s.x, s.y);
        }

        void paint (juce::Graphics& g) override
        {
            pro::drawText (g, pro::upper (pb::tr (key)), { 0.0f, 0.0f, labelW(), 20.0f }, labelFont(),
                           pro::lookOf (*this).tokens().faint, juce::Justification::centredLeft);
        }

    private:
        static juce::Font labelFont()   { return pro::font (9.5f, pro::Weight::bold, 0.12f); }
        float labelW() const            { return pro::textWidth (labelFont(), pro::upper (pb::tr (key))) + 1.0f; }
        pro::Pills pills;
        juce::String key;
    };

    //==============================================================================
    /** Bogenschieber, der nur über seinem Bogen Klicks annimmt (eng stehende Schieber überlappen sonst). */
    class Arc : public pro::ArcSlider
    {
    public:
        Arc (juce::AudioProcessorValueTreeState& p, const juce::String& id, int w) : pro::ArcSlider (p, id, w), arcW (w) {}
        bool hitTest (int x, int) override
        {
            const float x0 = ((float) getWidth() - (float) arcW) * 0.5f;
            return (float) x >= x0 - 8.0f && (float) x <= x0 + (float) arcW + 8.0f;
        }

    private:
        int arcW;
    };

    //==============================================================================
    /** Trennlinie (line). */
    class Rule : public juce::Component
    {
    public:
        Rule()                                    { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics& g) override   { g.fillAll (pro::lookOf (*this).tokens().line); }
    };

    //==============================================================================
    /** Anzeige oben: Echo-Zeitstrahl (10..610 x 14..246) und Filterkasten (624, 12, 322 x 236). */
    class Display : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit Display (juce::AudioProcessorValueTreeState& p)
            : lowCut (p, "lowcut"), highCut (p, "highcut"), bandFreq (p, "bandfreq"), bandGain (p, "bandgain"), bandQ (p, "bandq")
        {
        }

        Delay2Dsp::Settings s;
        float playMs = 0.0f;   // Abspielkopf
        float bpm = 120.0f;

        /** Zeitachse: kleinster Bereich, in den gut vier Echos der längeren Seite passen. */
        float span() const
        {
            const float t = juce::jmax (Delay2Dsp::effectiveTimeMs (s, 0), Delay2Dsp::effectiveTimeMs (s, 1));
            for (float sp : { 500.0f, 1000.0f, 2000.0f, 4000.0f, 8000.0f, 16000.0f })
                if (sp >= t * 4.5f)
                    return sp;
            return 20000.0f;
        }

        bool hitTest (int, int y) override   { return y < 252; }

        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            paintEchoes (g, look);
            paintFilter (g, look);
        }

        //--- Maus (Filter) -------------------------------------------------------------
        void mouseMove (const juce::MouseEvent& e) override
        {
            const int h = handleAt (e.position);
            if (h != hovered)
            {
                hovered = h;
                repaint (filterBox().expanded (8.0f).toNearestInt());
            }
            setMouseCursor (h == 2 ? juce::MouseCursor::UpDownLeftRightResizeCursor
                                   : h >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        }

        void mouseExit (const juce::MouseEvent&) override   { hovered = -1; repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragging = handleAt (e.position);
            if (dragging < 0)
                return;
            startX = handlePos (dragging).x;
            startY = handlePos (dragging).y;
            for (auto* r : refsOf (dragging))
                r->begin();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragging < 0)
                return;
            const float fine = e.mods.isShiftDown() ? pro::interact::fineFactor : 1.0f;
            const float hz = xToFreq (startX + (float) e.getDistanceFromDragStartX() * fine);
            auto refs = refsOf (dragging);
            refs[0]->setPlain (hz);
            if (dragging == 2 && s.bandType == Delay2Dsp::BandType::peak)
                refs[1]->setPlain (juce::jlimit (-18.0f, 18.0f, yToDb (startY + (float) e.getDistanceFromDragStartY() * fine)));
            repaint();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (dragging >= 0)
                for (auto* r : refsOf (dragging))
                    r->end();
            dragging = -1;
            repaint();
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const int h = handleAt (e.position);
            if (h >= 0)
                for (auto* r : refsOf (h))
                    r->reset();
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (handleAt (e.position) == 2)
                bandQ.setOnce01 (bandQ.value01() + pro::interact::wheelDelta (w, e.mods.isShiftDown()) * 4.0f);
        }

        juce::String getTooltip() override
        {
            const auto p = getMouseXYRelative().toFloat();
            if (filterBox().contains (p))   return pb::tr ("tip.filter");
            if (p.x < 616.0f)               return pb::tr ("tip.echoes");
            return {};
        }

    private:
        //--- Echos -------------------------------------------------------------------------
        static constexpr float echoX0 = 10.0f, echoW = 600.0f, cy = 130.0f, tapH = 96.0f;

        float ex (float ms, float sp) const   { return echoX0 + ms / sp * echoW; }

        static juce::String timeText (const Delay2Dsp::Settings& st, int side)
        {
            const int k = (st.link || side == 0) ? 0 : 1;
            auto t = pro::fmt::ms (Delay2Dsp::effectiveTimeMs (st, side));
            if (st.division[k] > 0)
                t = Delay2Dsp::divisionNames()[st.division[k]] + "  " + t;
            return t;
        }

        void paintEchoes (juce::Graphics& g, const pro::Look& look) const
        {
            const auto& T = look.tokens();
            const auto acc = look.acc();
            const float sp = span(), step = sp / 8.0f;
            const auto labelFont = pro::font (10.0f, pro::Weight::semiBold, 0.0f, true);

            for (int i = 1; i < 8; ++i)
            {
                const float ms = step * (float) i, x = ex (ms, sp);
                g.setColour (i % 4 == 0 ? T.grid2 : T.grid);
                g.fillRect (juce::Rectangle<float> (x - 0.5f, 20.0f, 1.0f, 220.0f));
                pro::drawText (g, pro::fmt::ms (ms), { x + 4.0f, 226.0f, 60.0f, pro::lineHeight (10.0f) }, labelFont, T.faint,
                               juce::Justification::centredLeft);
            }
            g.setColour (T.grid2);
            g.fillRect (juce::Rectangle<float> (echoX0, cy - 0.5f, echoW, 1.0f));

            // Spur des Abspielkopfs
            const float phX = ex (std::fmod (playMs, sp), sp);
            {
                juce::Graphics::ScopedSaveState state (g);
                g.reduceClipRegion (juce::Rectangle<int> (0, 0, 616, 260));
                g.setGradientFill (juce::ColourGradient::horizontal (acc.withAlpha (0.0f), phX - 60.0f,
                                                                     acc.withAlpha (look.dark ? 0.16f : 0.12f), phX));
                g.fillRect (juce::Rectangle<float> (phX - 60.0f, 14.0f, 60.0f, 232.0f));
            }

            // Echos: Impuls hinein (Ping-Pong nur links), Wiederholungen nach Feedback und Cross
            float a = 0.0f, b = 0.0f;
            Delay2Dsp::loopGains (s.freeze ? 1.0f : s.feedback, s.freeze ? 0.0f : s.cross, s.pingPong ? 1.0f : 0.0f, a, b);
            const float decay = juce::jlimit (0.03f, 1.0f, a + b);
            const float tL = Delay2Dsp::effectiveTimeMs (s, 0), tR = Delay2Dsp::effectiveTimeMs (s, 1);

            juce::Path env, envDashed;
            for (int i = 0; i <= 80; ++i)
            {
                const float ms = (float) i / 80.0f * sp;
                const float y = cy - tapH * std::pow (decay, juce::jmax (0.0f, ms / tL - 1.0f));
                if (i == 0) env.startNewSubPath (ex (ms, sp), y); else env.lineTo (ex (ms, sp), y);
            }
            const float dash[] = { 4.0f, 5.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (envDashed, env, dash, 2);
            g.setColour (acc.withAlpha (0.55f));
            g.fillPath (envDashed);

            struct Write { float t; int ch; float amp; };
            std::vector<Write> queue { { 0.0f, 0, 1.0f } };
            if (! s.pingPong)
                queue.push_back ({ 0.0f, 1, 1.0f });
            const float times[2] = { tL, tR };
            const auto rFill = look.dark ? pro::mix (acc, juce::Colours::white, 0.7f) : pro::mix (acc, juce::Colours::black, 0.75f);
            for (size_t q = 0; q < queue.size() && queue.size() < 400; ++q)
            {
                const auto w = queue[q];
                const float when = w.t + times[w.ch];
                const float x = ex (when, sp);
                if (x >= echoX0 + echoW || w.amp < 0.01f)
                    continue;
                const float h = juce::jmin (1.0f, w.amp) * tapH;
                const bool up = w.ch == 0;
                const bool flash = std::abs (std::fmod (playMs, sp) - when) < 60.0f;
                if (flash)
                {
                    g.setColour (acc.withAlpha (0.25f));
                    g.fillRoundedRectangle (up ? juce::Rectangle<float> (x - 7.0f, cy - h - 4.0f, 14.0f, h + 4.0f)
                                               : juce::Rectangle<float> (x - 7.0f, cy, 14.0f, h + 4.0f), 7.0f);
                }
                g.setColour (up ? acc.withAlpha (0.55f + 0.45f * (flash ? 1.0f : 0.0f))
                                : rFill.withAlpha (0.45f + 0.45f * (flash ? 1.0f : 0.0f)));
                g.fillRoundedRectangle (up ? juce::Rectangle<float> (x - 3.5f, cy - h, 7.0f, h)
                                           : juce::Rectangle<float> (x - 3.5f, cy, 7.0f, h), juce::jmin (3.5f, h * 0.5f));
                if (a > 0.0f) queue.push_back ({ when, w.ch, a * w.amp });
                if (b > 0.0f) queue.push_back ({ when, 1 - w.ch, b * w.amp });
            }

            g.setColour (look.A (look.dark ? 0.7f : 0.6f));
            g.fillRect (juce::Rectangle<float> (phX - 0.75f, 14.0f, 1.5f, 232.0f));

            // Beschriftung
            const auto big = pro::font (11.5f, pro::Weight::bold, 0.0f, true);
            pro::drawText (g, "L  " + timeText (s, 0), { 20.0f, 22.0f, 300.0f, pro::lineHeight (11.5f) }, big, T.text,
                           juce::Justification::centredLeft);
            auto r = "R  " + timeText (s, 1);
            if (std::abs (s.offsetMs) >= 0.05f)
                r << "  (" << signedValue (s.offsetMs, 1, "ms") << ")";
            if (s.link)
                r << "  " << juce::String::charToString ((juce::juce_wchar) 0x00b7) << " " << pro::upper (pb::tr ("param.link"));
            pro::drawText (g, r, { 20.0f, 204.0f, 400.0f, pro::lineHeight (11.5f) }, big, T.text, juce::Justification::centredLeft);

            const auto info = pro::upper (pb::tr (Delay2Dsp::TimeMode::digital == s.mode ? "choice.mode.digital"
                                                  : Delay2Dsp::TimeMode::bbd == s.mode   ? "choice.mode.bbd"
                                                                                          : "choice.mode.tape"))
                              + " " + juce::String::charToString ((juce::juce_wchar) 0x00b7) + " " + juce::String (juce::roundToInt (bpm)) + " BPM";
            pro::drawText (g, info, { 304.0f, 22.0f, 300.0f, pro::lineHeight (10.5f) }, pro::font (10.5f, pro::Weight::bold, 0.12f),
                           T.muted, juce::Justification::centredRight);
            if (s.freeze)
                pro::drawText (g, pro::upper (pb::tr ("param.freeze")), { 210.0f, 22.0f, 200.0f, pro::lineHeight (10.5f) },
                               pro::font (10.5f, pro::Weight::bold, 0.2f), look.accText());
        }

        //--- Filter ------------------------------------------------------------------------
        static juce::Rectangle<float> filterBox()   { return { 624.0f, 12.0f, 322.0f, 236.0f }; }
        static float bx (float hz)    { return 634.0f + std::log (hz / 20.0f) / std::log (1000.0f) * 302.0f; }
        static float xToFreq (float x){ return 20.0f * std::pow (1000.0f, (x - 634.0f) / 302.0f); }
        static float by (float db)    { return 130.0f - db * 3.2f; }
        static float yToDb (float y)  { return (130.0f - y) / 3.2f; }

        Delay2Dsp::FilterSet filtersFor (float octaves) const
        {
            Delay2Dsp::FilterSet f;
            f.set (juce::jlimit (10.0f, 21600.0f, s.lowCutHz * octaves), juce::jlimit (100.0f, 21600.0f, s.highCutHz * octaves), s.resonance,
                   s.bandType, juce::jlimit (20.0f, 21600.0f, s.bandHz * octaves), s.bandGainDb, s.bandQ, sampleRate);
            return f;
        }

        float responseDb (const Delay2Dsp::FilterSet& f, float hz) const
        {
            const double mag = f.magnitude (hz, sampleRate, s.lowCutHz > Delay2Dsp::lowCutOffHz, s.lowCutSteep,
                                            s.highCutHz < Delay2Dsp::highCutOffHz, s.highCutSteep, s.bandType != Delay2Dsp::BandType::off);
            return (float) (20.0 * std::log10 (juce::jmax (1.0e-6, mag)));
        }

        juce::Path curve (float octaves) const
        {
            const auto f = filtersFor (octaves);
            juce::Path p;
            for (int i = 0; i <= 160; ++i)
            {
                const float hz = 20.0f * std::pow (1000.0f, (float) i / 160.0f);
                const float y = juce::jmin (242.0f, by (responseDb (f, hz)));
                if (i == 0) p.startNewSubPath (bx (hz), y); else p.lineTo (bx (hz), y);
            }
            return p;
        }

        int numHandles() const   { return s.bandType != Delay2Dsp::BandType::off ? 3 : 2; }

        juce::Point<float> handlePos (int h) const
        {
            if (h == 2)
                return { bx (juce::jlimit (20.0f, 20000.0f, s.bandHz)), juce::jmin (242.0f, by (responseDb (filtersFor (1.0f), s.bandHz))) };
            const float hz = h == 0 ? juce::jmax (21.0f, s.lowCutHz) : juce::jmin (19800.0f, s.highCutHz);
            return { bx (hz), juce::jmin (242.0f, by (responseDb (filtersFor (1.0f), hz))) };
        }

        int handleAt (juce::Point<float> p) const
        {
            for (int h = numHandles() - 1; h >= 0; --h)   // Band zuerst (liegt oft auf der Kurve)
                if (handlePos (h).getDistanceFrom (p) < 13.0f)
                    return h;
            return -1;
        }

        std::vector<pro::ParamRef*> refsOf (int h)
        {
            if (h == 0) return { &lowCut };
            if (h == 1) return { &highCut };
            return { &bandFreq, &bandGain };
        }

        void paintFilter (juce::Graphics& g, const pro::Look& look) const
        {
            const auto& T = look.tokens();
            const auto acc = look.acc();
            const auto box = filterBox();
            g.setColour (look.dark ? juce::Colour (12, 14, 16).withAlpha (0.6f) : juce::Colours::white.withAlpha (0.7f));
            g.fillRoundedRectangle (box, 10.0f);
            g.setColour (T.line2);
            g.drawRoundedRectangle (box.reduced (0.5f), 10.0f, 1.0f);

            const auto labelFont = pro::font (10.0f, pro::Weight::semiBold, 0.0f, true);
            for (auto [hz, text] : { std::pair<float, const char*> { 100.0f, "100" }, { 1000.0f, "1k" }, { 10000.0f, "10k" } })
            {
                g.setColour (T.grid);
                g.fillRect (juce::Rectangle<float> (bx (hz) - 0.5f, 40.0f, 1.0f, 202.0f));
                pro::drawText (g, text, { bx (hz) + 4.0f, 226.0f, 40.0f, pro::lineHeight (10.0f) }, labelFont, T.faint,
                               juce::Justification::centredLeft);
            }
            for (float db : { 12.0f, 0.0f, -12.0f, -24.0f })
            {
                g.setColour (db == 0.0f ? T.grid2 : T.grid);
                g.fillRect (juce::Rectangle<float> (634.0f, by (db) - 0.5f, 302.0f, 1.0f));
            }

            {
                juce::Graphics::ScopedSaveState state (g);
                g.reduceClipRegion (box.reduced (1.0f).toNearestInt());
                if (s.modFilter > 0.001f)
                {
                    const float oct = 2.0f * s.modFilter;
                    g.setColour (acc.withAlpha (0.3f));
                    g.strokePath (curve (std::pow (2.0f, oct)), juce::PathStrokeType (1.0f));
                    g.strokePath (curve (std::pow (2.0f, -oct)), juce::PathStrokeType (1.0f));
                }
                const auto line = curve (1.0f);
                juce::Path fill (line);
                fill.lineTo (bx (20000.0f), 242.0f);
                fill.lineTo (bx (20.0f), 242.0f);
                fill.closeSubPath();
                g.setGradientFill (juce::ColourGradient::vertical (acc.withAlpha (look.dark ? 0.32f : 0.22f), 40.0f, acc.withAlpha (0.02f), 242.0f));
                g.fillPath (fill);
                g.setColour (acc.withAlpha (0.16f));
                g.strokePath (line, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (look.lineColour());
                g.strokePath (line, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            for (int h = 0; h < numHandles(); ++h)
            {
                const float r = (h == hovered || h == dragging) ? 6.0f * pro::interact::hoverGrow : 6.0f;
                const auto c = juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (handlePos (h));
                g.setColour (h == 2 ? acc : (look.dark ? juce::Colour (0xff16181b) : juce::Colours::white));
                g.fillEllipse (c);
                g.setColour (acc);
                g.drawEllipse (c, 2.0f);
            }

            const auto capFont = pro::font (10.5f, pro::Weight::bold, 0.0f, true);
            pro::drawText (g, pro::upper (pb::tr ("param.lowcut")) + "  " + cutText (lowCut.plain(), true), { 640.0f, 22.0f, 150.0f, pro::lineHeight (10.5f) },
                           capFont, T.text, juce::Justification::centredLeft);
            pro::drawText (g, pro::upper (pb::tr ("param.highcut")) + "  " + cutText (highCut.plain(), false), { 780.0f, 22.0f, 150.0f, pro::lineHeight (10.5f) },
                           capFont, T.text, juce::Justification::centredRight);

            // Wert-Chip am gezogenen Griff
            if (dragging >= 0)
            {
                auto text = dragging == 0 ? cutText (lowCut.plain(), true) : dragging == 1 ? cutText (highCut.plain(), false) : bandFreq.text();
                if (dragging == 2 && s.bandType == Delay2Dsp::BandType::peak)
                    text << "  " << bandGain.text();
                const auto p = handlePos (dragging);
                const auto cb = pro::chipBounds ({}, text, pro::ChipStyle::accent);
                const float x = juce::jlimit (box.getX() + 6.0f, box.getRight() - 6.0f - cb.getWidth(), p.x - cb.getWidth() * 0.5f);
                const float y = p.y - 36.0f < box.getY() + 34.0f ? p.y + 14.0f : p.y - 36.0f;
                pro::drawChip (g, { x, y }, text, look);
            }
        }

        static juce::String cutText (float v, bool low)
        {
            return (low ? v <= Delay2Dsp::lowCutOffHz : v >= Delay2Dsp::highCutOffHz) ? pb::tr ("kit.off") : pro::fmt::hz (v);
        }

        static constexpr double sampleRate = 48000.0;
        pro::ParamRef lowCut, highCut, bandFreq, bandGain, bandQ;
        int hovered = -1, dragging = -1;
        float startX = 0.0f, startY = 0.0f;
    };

    //==============================================================================
    class Editor : public pro::Editor
    {
    public:
        Editor (pb::Processor& p, std::function<Delay2Dsp::Settings()> readSettings, std::function<double()> readBpm)
            : pro::Editor (p, pro::accentFor ("Delay 2")), settings (std::move (readSettings)), bpm (std::move (readBpm)),
              params (p.params), display (p.params),
              timeL (p.params, "timeL"), timeR (p.params, "timeR"),
              divL (p.params, "divL", "label.left", 54.0f), divR (p.params, "divR", "label.right", 54.0f),
              band (p.params, "bandtype", "param.bandtype", 74.0f), mode (p.params, "mode", "param.mode", 62.0f),
              link (p.params, "link", "param.link", false), pingPong (p.params, "pingpong", "param.pingpong", false),
              freeze (p.params, "freeze", "param.freeze", true), lockMix (p.params, "mixlock", "param.mixlock", false),
              feedback (p.params, "feedback", 68), mix (p.params, "mix", 68), width (p.params, "width", 52), output (p.params, "output", 52),
              spread (p.params, "offset", 80), cross (p.params, "cross", 80), duck (p.params, "duck", 80),
              lowCut (p.params, "lowcut", 74), highCut (p.params, "highcut", 74), reso (p.params, "reso", 74),
              bandFreq (p.params, "bandfreq", 74), bandGain (p.params, "bandgain", 74), bandQ (p.params, "bandq", 74),
              age (p.params, "age", 74), lofi (p.params, "lofi", 74), diffuse (p.params, "diffuse", 74), drive (p.params, "drive", 74),
              pitch (p.params, "pitch", 74),
              rate (p.params, "modrate", 74), wow (p.params, "modtime", 74), flutter (p.params, "flutter", 74), filterMod (p.params, "modfilter", 74),
              lcSlope (p.params, "lcslope", "label.lc"), hcSlope (p.params, "hcslope", "label.hc")
        {
            auto& c = content();
            c.addAndMakeVisible (display);
            c.addAndMakeVisible (shade);
            c.addAndMakeVisible (rule);
            for (auto* comp : std::initializer_list<juce::Component*> { &timeL, &timeR, &divL, &divR, &band, &link, &pingPong, &freeze, &lockMix,
                                                                        &feedback, &mix, &width, &output, &spread, &cross, &duck, &tabs })
                c.addAndMakeVisible (comp);
            for (int t = 0; t < 3; ++t)
                for (auto* comp : tabControls (t))
                    c.addChildComponent (comp);

            // Werte: Cuts "Aus" am Bereichsende, Vorzeichen bei Spread/Pitch, Rate mit zwei Stellen
            lowCut.setFormatter ([] (float v) { return v <= Delay2Dsp::lowCutOffHz ? pb::tr ("kit.off") : pro::fmt::hz (v); });
            highCut.setFormatter ([] (float v) { return v >= Delay2Dsp::highCutOffHz ? pb::tr ("kit.off") : pro::fmt::hz (v); });
            spread.setFormatter ([] (float v) { return signedValue (v, 1, "ms"); });
            pitch.setFormatter ([] (float v) { return signedValue (v, 1, "st"); });
            rate.setFormatter ([] (float v) { return pro::fmt::number (v, 2) + " Hz"; });
            band.format = [] (int i, const juce::String& text) { return i == 0 ? pb::tr ("kit.off") : text; };

            link.setTooltipKey ("tip.link");
            pingPong.setTooltipKey ("tip.pingpong");
            spread.setTooltipKey ("tip.offset");
            wow.setTooltipKey ("tip.wow");
            flutter.setTooltipKey ("tip.flutter");
            mode.setTooltipKey ("tip.mode");
            freeze.setTooltipKey ("tip.freeze");
            lockMix.setTooltipKey ("tip.mixlock");

            tabs.onSelect = [this] (int t) { showTab (t); };
            setHintKey ("hint.delay");

            // Editor-Bild der Reiter: PB_DEMO_VIEW=character / modulation
            const auto view = juce::SystemStats::getEnvironmentVariable ("PB_DEMO_VIEW", {});
            tabs.selected = view == "character" ? 1 : view == "modulation" ? 2 : 0;
            showTab (tabs.selected);
            layoutContent();
            tick();
        }

    protected:
        void layoutContent() override
        {
            // Konsole: 262 hoch am unteren Rand des Inhalts (Oberkante 258), Maße aus Delay2.dc.html
            constexpr int top = contentH - 262;
            display.setBounds (0, 0, designW, contentH);
            shade.setBounds (0, top, designW, 262);
            rule.setBounds (150, top + 186, designW - 16 - 150, 1);

            timeL.setTopCentre (84, top + 6);
            timeR.setTopCentre (340, top + 6);
            divL.setTopCentre (212, top + 10);
            divR.setTopCentre (212, top + 98);
            link.setTopCentre (212, top + 42);
            pingPong.setTopCentre (212, top + 68);
            spread.setTopCentre (212, top + 134);

            feedback.setTopCentre (478, top + 22);
            cross.setTopCentre (478, top + 134);
            freeze.setTopCentre (592, top + 44);
            duck.setTopCentre (592, top + 134);
            lockMix.setTopCentre (700, top + 0);
            mix.setTopCentre (700, top + 22);
            width.setTopCentre (808, top + 34);
            output.setTopCentre (902, top + 34);

            band.setTopCentre (785, top - 68);
            tabs.setBounds (22, top + 192, 120, 3 * 23);

            for (int t = 0; t < 3; ++t)
            {
                int i = 0;
                for (auto* comp : tabControls (t))
                    if (auto* a = dynamic_cast<pro::ArcSlider*> (comp))
                        a->setTopCentre (290 + 92 * i++, top + 196);
            }
            for (auto* row : { &lcSlope, &hcSlope })
                row->setBounds (892 - 65, top + (row == &lcSlope ? 196 : 226), 130, 20);
            mode.setTopCentre (870, top + 206);
        }

        void tick() override
        {
            if (settings)
                display.s = settings();
            if (bpm)
                display.bpm = (float) bpm();
            display.playMs += 1000.0f / 30.0f;
            const float sp = display.span();
            if (display.playMs >= sp)
                display.playMs = std::fmod (display.playMs, sp);
            display.repaint (0, 0, designW, 252);

            const bool linked = display.s.link;
            timeR.setActive (! linked);
            divR.setActive (! linked);
        }

    private:
        std::vector<juce::Component*> tabControls (int t)
        {
            if (t == 0) return { &lowCut, &highCut, &reso, &bandFreq, &bandGain, &bandQ, &lcSlope, &hcSlope };
            if (t == 1) return { &age, &lofi, &diffuse, &drive, &pitch, &mode };
            return { &rate, &wow, &flutter, &filterMod };
        }

        void showTab (int t)
        {
            for (int i = 0; i < 3; ++i)
                for (auto* comp : tabControls (i))
                    comp->setVisible (i == t);
            tabs.selected = t;
            tabs.repaint();
        }

        std::function<Delay2Dsp::Settings()> settings;
        std::function<double()> bpm;
        juce::AudioProcessorValueTreeState& params;
        Display display;
        pro::ConsoleShade shade;
        Rule rule;
        pro::RingKnob timeL, timeR;
        StepField divL, divR, band, mode;
        Tag link, pingPong, freeze, lockMix;
        pro::Knob feedback, mix, width, output;
        pro::ArcSlider spread, cross, duck;
        Arc lowCut, highCut, reso, bandFreq, bandGain, bandQ;
        Arc age, lofi, diffuse, drive, pitch;
        Arc rate, wow, flutter, filterMod;
        SlopeRow lcSlope, hcSlope;
        TabList tabs;
    };
}
