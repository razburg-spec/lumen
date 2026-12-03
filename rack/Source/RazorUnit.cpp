// Shear (formerly Razor) inside the Pro Partner Rack: its processor, full interface and collapsed strip, from razor/Source.
#include "UnitPrelude.h"
namespace razor
{
    namespace BinaryData = ::RazorBin;
    #include "../../razor/Source/PluginEditor.h"
    #include "../../razor/Source/CompactView.h"
}
#include "Units.h"

namespace
{
    struct RazorFull : UnitPanel
    {
        explicit RazorFull (razor::RazorProcessor& p) : view (p)
        {
            view.setLookAndFeel (&lookAndFeel);
            addAndMakeVisible (view);
            setSize (razor::RazorView::designWidth, razor::RazorView::designHeight);
            startTimerHz (30);
        }
        ~RazorFull() override { view.setLookAndFeel (nullptr); }
        void resized() override { view.setBounds (getLocalBounds()); }
        void timerCallback() override { view.poll(); }

        razor::RbaLookAndFeel lookAndFeel;
        razor::RazorView view;
    };

    struct RazorStrip : UnitPanel
    {
        explicit RazorStrip (razor::RazorProcessor& p) : strip (p)
        {
            strip.setLookAndFeel (&lookAndFeel);
            strip.setInterceptsMouseClicks (false, true);
            addAndMakeVisible (strip);
            setSize (razor::RazorCompact::designWidth, razor::RazorCompact::designHeight);
            startTimerHz (30);
        }
        ~RazorStrip() override { strip.setLookAndFeel (nullptr); }
        void resized() override { strip.setBounds (getLocalBounds()); }
        void timerCallback() override { strip.poll(); }
        juce::Rectangle<int> controlsArea() const override { return strip.controlsArea(); }

        razor::RbaLookAndFeel lookAndFeel;
        razor::RazorCompact strip;
    };

    struct RazorUnit : RackUnit
    {
        juce::String getName() const override { return "Shear"; }
        juce::String getKey() const override { return "razor"; }
        juce::AudioProcessor& getProcessor() override { return processor; }
        std::unique_ptr<UnitPanel> createFull() override { return std::make_unique<RazorFull> (processor); }
        std::unique_ptr<UnitPanel> createCompact() override { return std::make_unique<RazorStrip> (processor); }
        float getGainReductionDb() override { return processor.meters().clipDb.load(); }

        razor::RazorProcessor processor;
    };
}

std::unique_ptr<RackUnit> makeRazorUnit() { return std::make_unique<RazorUnit>(); }
