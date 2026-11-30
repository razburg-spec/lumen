#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_audio_processors/juce_audio_processors.h>

// Opening size of a plug-in window.
//
// The first time, a plug-in opens large: about 70% of the main screen's width (at most 80% of its
// height), so the knobs and the text are easy to read. Once the user resizes the
// window, the size they chose when closing it is remembered for that plug-in on this computer and
// used the next time. This is a per-computer preference (a small file in the user's settings
// folder), not part of the session, so saved sessions are unaffected.
namespace rba::EditorSize
{
    inline std::unique_ptr<juce::PropertiesFile> settingsFile()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "Window";
        o.folderName = "Raz Burg AudioCrafts";
        o.osxLibrarySubFolder = "Application Support";
        o.filenameSuffix = ".settings";
        o.commonToAllUsers = false;
        return std::make_unique<juce::PropertiesFile> (o);
    }

    // Pro Tools on Windows gives an AAX window no display scaling: the plug-in draws one of its units
    // per physical pixel, while JUCE measures the screen in scaled units (a 4K screen at 175% reads as
    // 2194 wide). Measure that screen in physical pixels there, or the window opens far too small.
    inline bool unitsArePhysicalPixels (juce::AudioProcessor::WrapperType wrapper)
    {
       #if JUCE_WINDOWS
        return wrapper == juce::AudioProcessor::wrapperType_AAX;
       #else
        juce::ignoreUnused (wrapper);
        return false;
       #endif
    }

    // Largest scale at which a designW x designH window takes at most the given share of the main display.
    inline float fitScale (int designW, int designH, float shareW, float shareH, bool physical)
    {
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto area = (d->userArea.toDouble() * (physical ? d->scale : 1.0)).toNearestInt();
            if (area.getWidth() > 200 && area.getHeight() > 200)
                return juce::jmin (shareW * (float) area.getWidth() / (float) designW,
                                   shareH * (float) area.getHeight() / (float) designH);
        }
        return 1.0f;
    }

    // The scale to open with: the size the user last chose, or a large default (about 70% of the
    // main screen's width, never more than 80% of its height, and at least the design size when
    // that fits). On a 4K screen at 100% this opens a 1260 px design at about 2.1x.
    inline float initialScale (const juce::String& key, int designW, int designH, float minScale, float maxScale,
                               juce::AudioProcessor::WrapperType wrapper)
    {
        const bool physical = unitsArePhysicalPixels (wrapper);
        const float whole = fitScale (designW, designH, 1.0f, 0.95f, physical);   // never larger than the screen
        float s = fitScale (designW, designH, 0.70f, 0.80f, physical);
        s = juce::jmax (s, juce::jmin (1.0f, whole));
        if (auto f = settingsFile())
            if (f->containsKey (key + "Scale"))
                s = (float) f->getDoubleValue (key + "Scale", s);
        return juce::jlimit (minScale, juce::jmax (minScale, juce::jmin (maxScale, whole)), s);
    }

    inline void rememberScale (const juce::String& key, float scale)
    {
        if (scale <= 0.0f)
            return;
        if (auto f = settingsFile())
        {
            if (std::abs (f->getDoubleValue (key + "Scale", -1.0) - scale) < 0.005)
                return;
            f->setValue (key + "Scale", (double) scale);
            f->saveIfNeeded();
        }
    }

    // From resized(): the size is written straight away (a tiny file, and identical values are skipped),
    // so it is kept even when a host never destroys the window.
    inline void rememberScaleSoon (const juce::String& key, float scale) { rememberScale (key, scale); }
}
