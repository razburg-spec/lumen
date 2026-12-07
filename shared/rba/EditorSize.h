#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_audio_processors/juce_audio_processors.h>

// Opening size of a plug-in window.
//
// The first time, a plug-in opens large: about 62% of the main screen's width (at most 90% of its
// height), so the knobs and the text are easy to read. Once the user resizes the
// window, the size they chose when closing it is remembered for that plug-in on this computer and
// used the next time. This is a per-computer preference (a small file in the user's settings
// folder), not part of the session, so saved sessions are unaffected.
namespace rba::EditorSize
{
    // The opening size Raz chose (2026-12-01, from Prism 1.1.0 in Pro Tools on his MacBook): about 62%
    // of the screen width, never taller than 90% of the screen height.
    constexpr float defaultWidthShare = 0.62f, maxHeightShare = 0.90f;

    // A few plug-ins open a little smaller than the shared default (Raz 2026-12-07: Chroma about 12%
    // smaller). Only the first opening uses this; a size the user chose is always kept.
    inline float widthShareFor (const juce::String& key)
    {
        if (key.startsWith ("Chroma")) return defaultWidthShare * 0.88f;
        return defaultWidthShare;
    }

    // Saved sizes are kept apart per plug-in format: Pro Tools on Windows measures an AAX window in
    // physical pixels, other hosts in scaled ones, so one number cannot serve both. Each plug-in
    // binary is one format, so the suffix is set once, by initialScale().
    inline juce::String& formatSuffix() { static juce::String s; return s; }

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

    // The scale to open with: the size the user last chose, or a large default (about 62% of the
    // main screen's width, never more than 90% of its height). On a 1512 pt MacBook screen a
    // 1260-wide design opens at about 0.74x; on a 4K screen at 100% at about 1.9x.
    inline float initialScale (const juce::String& key, int designW, int designH, float minScale, float maxScale,
                               juce::AudioProcessor::WrapperType wrapper)
    {
        formatSuffix() = wrapper == juce::AudioProcessor::wrapperType_AAX ? "AAX" : "";
        const bool physical = unitsArePhysicalPixels (wrapper);
        const float whole = fitScale (designW, designH, 1.0f, 0.95f, physical);   // never larger than the screen
        float s = fitScale (designW, designH, widthShareFor (key), maxHeightShare, physical);
        if (auto f = settingsFile())
            if (f->containsKey (key + formatSuffix() + "Scale2"))
                s = (float) f->getDoubleValue (key + formatSuffix() + "Scale2", s);
        return juce::jlimit (minScale, juce::jmax (minScale, juce::jmin (maxScale, whole)), s);
    }

    inline void rememberScale (const juce::String& key, float scale)
    {
        if (scale <= 0.0f)
            return;
        if (auto f = settingsFile())
        {
            const auto name = key + formatSuffix() + "Scale2";
            if (std::abs (f->getDoubleValue (name, -1.0) - scale) < 0.005)
                return;
            f->setValue (name, (double) scale);
            f->saveIfNeeded();
        }
    }

    // From resized(): the size is written straight away (a tiny file, and identical values are skipped),
    // so it is kept even when a host never destroys the window.
    inline void rememberScaleSoon (const juce::String& key, float scale) { rememberScale (key, scale); }
    inline bool hasSavedSize (const juce::String& key)
    {
        auto f = settingsFile();
        return f != nullptr && f->containsKey (key + formatSuffix() + "Scale2");
    }

    // The final word on the opening size: once the window is on screen, compare its real
    // size with the real size of the monitor it is on (on Windows read from Windows itself, so whatever
    // a host does with display scaling cancels out) and resize it if it came out too small or too big.
    // A first opening goes to about 62% of the monitor's width (at most 90% of its height); a size
    // the user chose is always kept (only shrunk if it no longer fits on the screen).
    // Call once from the editor's constructor, after its first setSize().
    class OnScreenCheck : private juce::Timer, private juce::ComponentListener
    {
    public:
        static void attach (juce::AudioProcessorEditor& e, const juce::String& key)
        {
           #if JUCE_WINDOWS
            new OnScreenCheck (e, key);   // deletes itself when done or when the editor goes away
           #else
            // On the Mac, initialScale() already measures the screen in the same points the host
            // uses, so the opening size is right without a second resize after opening.
            juce::ignoreUnused (e, key);
           #endif
        }

        // Largest height (in the editor's own units) that still fits on the screen the editor is on,
        // or 0 when that cannot be told yet (not on screen).
        static int maxFittingHeight (juce::Component& editor, float share = 0.95f)
        {
            float ws = 0.0f, hs = 0.0f;
            if (! editor.isShowing() || editor.getPeer() == nullptr || editor.getHeight() <= 0 || ! measure (&editor, ws, hs) || hs <= 0.0f)
                return 0;
            return juce::roundToInt ((float) editor.getHeight() * share / hs);
        }

    private:
        OnScreenCheck (juce::AudioProcessorEditor& e, const juce::String& k) : editor (&e), key (k)
        {
            e.addComponentListener (this);
            startTimer (250);
        }
        ~OnScreenCheck() override
        {
            if (editor != nullptr)
                editor->removeComponentListener (this);
        }
        void componentBeingDeleted (juce::Component&) override { editor = nullptr; stopTimer(); juce::MessageManager::callAsync ([this] { delete this; }); }

        void timerCallback() override
        {
            if (editor == nullptr) return;
            if (++tries > 40) { finish(); return; }   // ten seconds without a window: give up
            if (! editor->isShowing() || editor->getPeer() == nullptr) return;
            float widthShare = 0.0f, heightShare = 0.0f;
            if (! measure (editor, widthShare, heightShare) || widthShare <= 0.02f) return;
            const bool saved = hasSavedSize (key);
            // Wanted: 62% of the width, but never more than 90% of the height (a tall plug-in on a
            // laptop screen is limited by the height).
            const float factor = juce::jmin (widthShareFor (key) / widthShare, maxHeightShare / juce::jmax (heightShare, 0.01f));
            // A size the user chose is never enlarged, even at the plug-in's minimum size (Raz
            // 2026-12-07: shrinking to the minimum used to jump back to the default on reopening);
            // it is only shrunk if it no longer fits on this screen.
            const bool fix = saved ? (heightShare > 0.97f && factor < 1.0f) : (factor > 1.08f || factor < 0.95f);
            if (fix)
            {
                const int w = juce::roundToInt ((float) editor->getWidth() * factor), h = juce::roundToInt ((float) editor->getHeight() * factor);
                if (auto* c = editor->getConstrainer())
                    c->setSizeLimits (juce::jmin (c->getMinimumWidth(), w), juce::jmin (c->getMinimumHeight(), h),
                                      juce::jmax (c->getMaximumWidth(), w), juce::jmax (c->getMaximumHeight(), h));
                editor->setSize (w, h);
            }
            finish();
        }

        void finish()
        {
            stopTimer();
            if (editor != nullptr) { editor->removeComponentListener (this); editor = nullptr; }
            juce::MessageManager::callAsync ([this] { delete this; });
        }

       #if JUCE_WINDOWS
        struct WinRect { long left, top, right, bottom; };
        struct WinMonitorInfo { unsigned long cbSize; WinRect monitor, work; unsigned long flags; };

        static bool measure (juce::Component* editor, float& widthShare, float& heightShare)
        {
            static juce::DynamicLibrary user32 ("user32.dll");
            using GetWindowRectFn = int (__stdcall*) (void*, WinRect*);
            using MonitorFromWindowFn = void* (__stdcall*) (void*, unsigned long);
            using GetMonitorInfoFn = int (__stdcall*) (void*, WinMonitorInfo*);
            auto getWindowRect = (GetWindowRectFn) user32.getFunction ("GetWindowRect");
            auto monitorFromWindow = (MonitorFromWindowFn) user32.getFunction ("MonitorFromWindow");
            auto getMonitorInfo = (GetMonitorInfoFn) user32.getFunction ("GetMonitorInfoW");
            if (editor->getPeer() == nullptr) return false;
            auto* hwnd = editor->getPeer()->getNativeHandle();
            if (getWindowRect == nullptr || monitorFromWindow == nullptr || getMonitorInfo == nullptr || hwnd == nullptr)
                return false;
            WinRect r {};
            if (! getWindowRect (hwnd, &r)) return false;
            auto* monitor = monitorFromWindow (hwnd, 2 /* MONITOR_DEFAULTTONEAREST */);
            WinMonitorInfo mi {}; mi.cbSize = sizeof (mi);
            if (monitor == nullptr || ! getMonitorInfo (monitor, &mi)) return false;
            const float mw = (float) (mi.work.right - mi.work.left), mh = (float) (mi.work.bottom - mi.work.top);
            if (mw < 200.0f || mh < 200.0f) return false;
            // The window's own rectangle: the editor's peer may also hold host chrome, so scale the
            // peer's size by the editor's share of it.
            const float pw = (float) juce::jmax (1, editor->getPeer()->getComponent().getWidth());
            const float ph = (float) juce::jmax (1, editor->getPeer()->getComponent().getHeight());
            widthShare = (float) (r.right - r.left) * ((float) editor->getWidth() / pw) / mw;
            heightShare = (float) (r.bottom - r.top) * ((float) editor->getHeight() / ph) / mh;
            return true;
        }
       #else
        // macOS and Linux: window and screen are both in the same points, so JUCE's own numbers will
        // do. The display is the one the window is actually on, not the main one.
        static bool measure (juce::Component* editor, float& widthShare, float& heightShare)
        {
            const auto bounds = editor->getScreenBounds();
            const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (bounds);
            if (d == nullptr || d->userArea.getWidth() < 200 || d->userArea.getHeight() < 200)
                return false;
            widthShare = (float) bounds.getWidth() / (float) d->userArea.getWidth();
            heightShare = (float) bounds.getHeight() / (float) d->userArea.getHeight();
            return true;
        }
       #endif

        juce::AudioProcessorEditor* editor = nullptr;
        juce::String key;
        int tries = 0;
    };
}
