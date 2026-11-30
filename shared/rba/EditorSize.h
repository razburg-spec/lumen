#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_data_structures/juce_data_structures.h>

// Opening size of a plug-in window.
//
// The first time, a plug-in opens large: as big as fits comfortably on the main screen (about 85% of
// its width and height), so the knobs and the text are easy to read. Once the user resizes the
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

    // Largest scale at which a designW x designH window fits comfortably on the main display.
    inline float fitScale (int designW, int designH)
    {
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto area = d->userArea;
            return juce::jmin (0.85f * (float) area.getWidth() / (float) designW,
                               0.85f * (float) area.getHeight() / (float) designH);
        }
        return 1.0f;
    }

    // The scale to open with: the remembered one, or the large default.
    inline float initialScale (const juce::String& key, int designW, int designH, float minScale, float maxScale)
    {
        const float fit = fitScale (designW, designH);
        float s = juce::jmin (fit, 1.5f);   // large by default, but not absurdly so on a big screen
        if (auto f = settingsFile())
            if (f->containsKey (key + "Scale"))
                s = (float) f->getDoubleValue (key + "Scale", s);
        return juce::jlimit (minScale, juce::jmax (minScale, juce::jmin (maxScale, fit * 1.1f)), s);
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
}
