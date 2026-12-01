// Gravity inside the Pro Partner Rack: its processor, full interface and collapsed strip, from gravity/Source.
#include "UnitPrelude.h"
namespace gravity
{
    namespace BinaryData = ::GravityBin;
    #include "../../gravity/Source/PluginEditor.h"
    #include "../../gravity/Source/CompactView.h"
}
#include "Units.h"

namespace
{
    struct GravityFull : UnitPanel
    {
        explicit GravityFull (gravity::GravityProcessor& p) : view (p)
        {
            view.setLookAndFeel (&lookAndFeel);
            addAndMakeVisible (view);
            setSize (gravity::GravityView::designWidth, gravity::GravityView::designHeight);
            startTimerHz (30);
        }
        ~GravityFull() override { view.setLookAndFeel (nullptr); }
        void resized() override { view.setBounds (getLocalBounds()); }
        void timerCallback() override { view.poll(); }

        gravity::RbaLookAndFeel lookAndFeel;
        gravity::GravityView view;
    };

    struct GravityStrip : UnitPanel
    {
        explicit GravityStrip (gravity::GravityProcessor& p) : strip (p)
        {
            strip.setLookAndFeel (&lookAndFeel);
            strip.setInterceptsMouseClicks (false, true);
            addAndMakeVisible (strip);
            setSize (gravity::GravityCompact::designWidth, gravity::GravityCompact::designHeight);
            startTimerHz (30);
        }
        ~GravityStrip() override { strip.setLookAndFeel (nullptr); }
        void resized() override { strip.setBounds (getLocalBounds()); }
        void timerCallback() override { strip.poll(); }
        juce::Rectangle<int> controlsArea() const override { return strip.controlsArea(); }

        gravity::RbaLookAndFeel lookAndFeel;
        gravity::GravityCompact strip;
    };

    struct GravityUnit : RackUnit
    {
        juce::String getName() const override { return "Gravity"; }
        juce::String getKey() const override { return "gravity"; }
        juce::AudioProcessor& getProcessor() override { return processor; }
        std::unique_ptr<UnitPanel> createFull() override { return std::make_unique<GravityFull> (processor); }
        std::unique_ptr<UnitPanel> createCompact() override { return std::make_unique<GravityStrip> (processor); }
        float getGainReductionDb() override { return processor.meters().gainReductionDb.load(); }

        gravity::GravityProcessor processor;
    };
}

std::unique_ptr<RackUnit> makeGravityUnit() { return std::make_unique<GravityUnit>(); }
