#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>
#include <functional>

// Knob mouse conventions shared by every RBA AudioCrafts plug-in, matching what pro digital EQs
// and dynamics plug-ins do:
//
//   drag up / right           change the value
//   Shift + drag / wheel      fine adjustment (can be pressed or released mid-drag)
//   Cmd-click (Mac)           reset to the default
//   Ctrl-click (Windows)      reset to the default
//   double-click              type a value (1k, 2.5k, A4, -3, 50% ...); Return applies, Esc cancels
//   mouse wheel               change the value
//
// Inside Pro Tools the host's own conventions apply instead, so the plug-in feels like the rest of
// the session: Option/Alt-click resets, Cmd-drag (Mac) / Ctrl-drag (Windows) adjusts finely.
//
// Interface only: no parameter or saved-state changes.

namespace rba
{
    // Frequency from a note name: "A4" = 440 Hz, "C#2", "Eb3", "C#2+13" (cents). Returns <= 0 if not a note.
    inline float noteToHz (juce::String t)
    {
        t = t.trim().toUpperCase();
        if (t.isEmpty() || ! juce::String ("ABCDEFG").containsChar (t[0]))
            return 0.0f;
        static const int semis[] = { 9, 11, 0, 2, 4, 5, 7 };   // A B C D E F G
        int semitone = semis[t[0] - 'A'];
        int i = 1;
        if (i < t.length() && (t[i] == '#' || t[i] == 'B'))
        {
            // "B" after the letter is a flat sign (we upper-cased "Eb").
            semitone += t[i] == '#' ? 1 : -1;
            ++i;
        }
        const auto rest = t.substring (i);
        int signPos = -1;
        for (int k = 1; k < rest.length(); ++k)
            if (rest[k] == '+' || rest[k] == '-') { signPos = k; break; }
        const auto octaveText = signPos > 0 ? rest.substring (0, signPos) : rest;
        if (octaveText.isEmpty() || ! octaveText.containsOnly ("-0123456789"))
            return 0.0f;
        const int octave = octaveText.getIntValue();
        const float cents = signPos > 0 ? rest.substring (signPos).getFloatValue() : 0.0f;
        const float midi = (float) ((octave + 1) * 12 + semitone) + cents / 100.0f;
        return 440.0f * std::pow (2.0f, (midi - 69.0f) / 12.0f);
    }

    // Frequency typed by a user: "1000", "1k", "2.5 kHz", "250hz", "A4", "C#2+13". Returns <= 0 if unreadable.
    inline float parseHz (juce::String t)
    {
        t = t.trim();
        if (const float note = noteToHz (t); note > 0.0f)
            return note;
        t = t.toLowerCase().removeCharacters (" ");
        bool kilo = false;
        if (t.endsWith ("khz")) { kilo = true; t = t.dropLastCharacters (3); }
        else if (t.endsWith ("hz")) t = t.dropLastCharacters (2);
        if (t.endsWith ("k")) { kilo = true; t = t.dropLastCharacters (1); }
        if (t.isEmpty() || ! t.containsOnly ("0123456789.,"))
            return 0.0f;
        return t.replaceCharacter (',', '.').getFloatValue() * (kilo ? 1000.0f : 1.0f);
    }

    // A value typed into a knob, in the parameter's own units. False if it can't be read.
    inline bool parseUserValue (const juce::RangedAudioParameter& p, juce::String text, float& plain)
    {
        text = text.trim();
        if (text.isEmpty())
            return false;

        if (auto* choice = dynamic_cast<const juce::AudioParameterChoice*> (&p))
        {
            for (int i = 0; i < choice->choices.size(); ++i)
                if (choice->choices[i].equalsIgnoreCase (text) || choice->choices[i].startsWithIgnoreCase (text))
                {
                    plain = (float) i;
                    return true;
                }
        }

        auto t = text.toLowerCase().removeCharacters (" ");
        if (t.endsWith ("%") && p.getLabel() != "%")
        {
            // "50%" = halfway along the knob, for any kind of value.
            const auto num = t.dropLastCharacters (1);
            if (num.isEmpty() || ! num.containsOnly ("-0123456789.,"))
                return false;
            plain = p.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, num.replaceCharacter (',', '.').getFloatValue() / 100.0f));
            return true;
        }

        const auto unit = p.getLabel();
        if (unit == "Hz")
        {
            const float hz = parseHz (text);
            if (hz <= 0.0f)
                return false;
            plain = hz;
            return true;
        }
        if (unit == "dB" && (t == "-inf" || t == "-infdb"))
        {
            plain = p.getNormalisableRange().start;
            return true;
        }

        float scale = 1.0f;
        if (unit == "ms" && t.endsWith ("s") && ! t.endsWith ("ms")) scale = 1000.0f;   // "1.2 s" into a ms knob
        if (unit == "s" && t.endsWith ("ms")) scale = 0.001f;
        if (unit == "ratio") t = t.upToFirstOccurrenceOf (":", false, false);
        t = t.retainCharacters ("-+0123456789.,");
        if (t.isEmpty() || t == "-" || t == "+")
            return false;
        plain = t.replaceCharacter (',', '.').getFloatValue() * scale;
        return true;
    }

    inline bool hostIsProTools()
    {
        static const bool pt = juce::PluginHostType().isProTools();
        return pt;
    }

    // The footer hint for knobs, matching what ProSlider really does in this host.
    inline juce::String knobHint()
    {
        const auto dot = juce::String::fromUTF8 ("  \xc2\xb7  ");
       #if JUCE_MAC
        if (hostIsProTools())
            return "Double-click: type a value" + dot + juce::String::fromUTF8 ("\xe2\x8c\xa5-click resets") + dot + juce::String::fromUTF8 ("\xe2\x8c\x98-drag: fine");
        return "Double-click: type a value" + dot + juce::String::fromUTF8 ("\xe2\x8c\x98-click resets") + dot + "Shift-drag: fine";
       #else
        if (hostIsProTools())
            return "Double-click: type a value" + dot + "Alt-click resets" + dot + "Ctrl-drag: fine";
        return "Double-click: type a value" + dot + "Ctrl-click resets" + dot + "Shift-drag: fine";
       #endif
    }

    class ProSlider : public juce::Slider
    {
    public:
        ProSlider()
        {
            setVelocityBasedMode (false);
            setVelocityModeParameters (1.0, 1, 0.0, false, juce::ModifierKeys::noModifiers);
            setDoubleClickReturnValue (false, 0.0);
        }

        ~ProSlider() override { closeEntry (false); }

        // The parameter behind this knob (for its default value, its gestures and typed values).
        void setParameter (juce::RangedAudioParameter* p) { param = p; }
        juce::RangedAudioParameter* getParameter() const { return param; }

        // Text shown when typing starts (the knob's own readout) and styling of the entry box.
        std::function<juce::String()> textForEntry;
        std::function<void (juce::TextEditor&)> styleEntry;

        static constexpr double fineFactor = 0.12;
        static constexpr double pixelsForFullRange = 200.0;

        static bool isFine (const juce::ModifierKeys& m)
        {
            return m.isShiftDown() || (hostIsProTools() && m.isCommandDown());
        }
        static bool isReset (const juce::ModifierKeys& m)
        {
            if (m.isPopupMenu())
                return false;
            return hostIsProTools() ? m.isAltDown() : m.isCommandDown();
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            closeEntry (true);
            dragging = false;
            if (! isEnabled() || e.mods.isPopupMenu())
                return;
            if (isReset (e.mods))
            {
                resetToDefault();
                return;
            }
            dragging = true;
            lastPos = e.position;
            dragProportion = valueToProportionOfLength (getValue());
            juce::Slider::mouseDown (e);   // starts the host gesture
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! dragging)
                return;
            const auto d = e.position - lastPos;
            lastPos = e.position;
            double delta = (double) (d.x - d.y) / pixelsForFullRange;
            if (isFine (e.mods))
                delta *= fineFactor;
            dragProportion = juce::jlimit (0.0, 1.0, dragProportion + delta);
            setValue (proportionOfLengthToValue (dragProportion), juce::sendNotificationSync);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! dragging)
                return;
            dragging = false;
            juce::Slider::mouseUp (e);     // ends the host gesture
        }

        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            if (isEnabled())
                openEntry();
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
        {
            if (! isFine (e.mods))
            {
                juce::Slider::mouseWheelMove (e, wheel);
                return;
            }
            // macOS turns Shift + wheel into a sideways scroll: read it as the same vertical turn.
            auto w = wheel;
            const float v = std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? wheel.deltaX : wheel.deltaY;
            w.deltaX = 0.0f;
            w.deltaY = v * (float) fineFactor;
            juce::Slider::mouseWheelMove (e, w);
        }

        void resetToDefault()
        {
            if (param == nullptr)
                return;
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->getDefaultValue());
            param->endChangeGesture();
        }

        void openEntry()
        {
            auto* parent = getParentComponent();
            if (param == nullptr || parent == nullptr)
                return;
            closeEntry (false);
            entry = std::make_unique<juce::TextEditor>();
            auto& ed = *entry;
            ed.setJustification (juce::Justification::centred);
            ed.setSelectAllWhenFocused (true);
            if (styleEntry) styleEntry (ed);
            ed.setText (textForEntry ? textForEntry() : param->getCurrentValueAsText(), false);
            parent->addAndMakeVisible (ed);
            const int w = juce::jmax (getWidth() + 24, 84);
            ed.setBounds (juce::Rectangle<int> (w, 24).withCentre (getBounds().getCentre()));
            ed.onReturnKey = [this] { closeEntry (true); };
            ed.onEscapeKey = [this] { closeEntry (false); };
            ed.onFocusLost = [this]
            {
                juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ProSlider> (this)]
                                                 { if (safe != nullptr) safe->closeEntry (true); });
            };
            ed.grabKeyboardFocus();
            ed.selectAll();
        }

        void closeEntry (bool apply)
        {
            if (entry == nullptr)
                return;
            auto ed = std::move (entry);   // a re-entrant call (focus lost) finds nothing to close
            float plain = 0.0f;
            if (apply && param != nullptr && parseUserValue (*param, ed->getText(), plain))
            {
                const auto& range = param->getNormalisableRange();
                plain = juce::jlimit (range.start, range.end, plain);
                param->beginChangeGesture();
                param->setValueNotifyingHost (param->convertTo0to1 (plain));
                param->endChangeGesture();
            }
            if (auto* parent = ed->getParentComponent())
                parent->removeChildComponent (ed.get());
        }

    private:
        juce::RangedAudioParameter* param = nullptr;
        std::unique_ptr<juce::TextEditor> entry;
        juce::Point<float> lastPos;
        double dragProportion = 0.0;
        bool dragging = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProSlider)
    };
}
