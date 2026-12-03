// Vertex inside the Pro Partner Rack: its processor, full interface and collapsed strip, from vertex/Source.
#include "UnitPrelude.h"
namespace vertex
{
    namespace BinaryData = ::VertexBin;
    #include "../../vertex/Source/PluginEditor.h"
    #include "../../vertex/Source/CompactView.h"
}
#include "Units.h"

namespace
{
    struct VertexFull : UnitPanel
    {
        explicit VertexFull (vertex::VertexProcessor& p) : view (p)
        {
            view.setLookAndFeel (&lookAndFeel);
            addAndMakeVisible (view);
            setSize (vertex::VertexView::designWidth, vertex::VertexView::designHeight);
            startTimerHz (30);
        }
        ~VertexFull() override { view.setLookAndFeel (nullptr); }
        void resized() override { view.setBounds (getLocalBounds()); }
        void timerCallback() override { view.poll(); }

        vertex::RbaLookAndFeel lookAndFeel;
        vertex::VertexView view;
    };

    struct VertexStrip : UnitPanel
    {
        explicit VertexStrip (vertex::VertexProcessor& p) : strip (p)
        {
            strip.setLookAndFeel (&lookAndFeel);
            strip.setInterceptsMouseClicks (false, true);
            addAndMakeVisible (strip);
            setSize (vertex::VertexCompact::designWidth, vertex::VertexCompact::designHeight);
            startTimerHz (30);
        }
        ~VertexStrip() override { strip.setLookAndFeel (nullptr); }
        void resized() override { strip.setBounds (getLocalBounds()); }
        void timerCallback() override { strip.poll(); }
        juce::Rectangle<int> controlsArea() const override { return strip.controlsArea(); }

        vertex::RbaLookAndFeel lookAndFeel;
        vertex::VertexCompact strip;
    };

    struct VertexUnit : RackUnit
    {
        juce::String getName() const override { return "Vertex"; }
        juce::String getKey() const override { return "vertex"; }
        juce::AudioProcessor& getProcessor() override { return processor; }
        std::unique_ptr<UnitPanel> createFull() override { return std::make_unique<VertexFull> (processor); }
        std::unique_ptr<UnitPanel> createCompact() override { return std::make_unique<VertexStrip> (processor); }
        float getGainReductionDb() override { return processor.meters().gainReductionDb.load(); }

        vertex::VertexProcessor processor;
    };
}

std::unique_ptr<RackUnit> makeVertexUnit() { return std::make_unique<VertexUnit>(); }
