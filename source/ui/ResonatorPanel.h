#pragma once

#include "dsp/Resonator.h"

#include <foleys_gui_magic/foleys_gui_magic.h>

namespace pms
{

/** Zeigt die Drehknoepfe des gerade gewaehlten Resonators.

    Die Knoepfe werden aus der Modellbeschreibung erzeugt - ein neues Faust-Modell
    bekommt sein UI also automatisch, ohne dass hier etwas geaendert werden muss. */
class ResonatorPanel final : public juce::Component
{
public:
    explicit ResonatorPanel (juce::AudioProcessorValueTreeState& state);

    void resized() override;
    void paint (juce::Graphics&) override;
    void colourChanged() override       { applyColours(); }

private:
    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void rebuild (int modelIndex);
    void applyColours();

    static constexpr int maxKnobSize = 92;

    juce::AudioProcessorValueTreeState& state;
    juce::OwnedArray<Knob> knobs;
    juce::String description;
    juce::ParameterAttachment modelAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResonatorPanel)
};

/** Bindet das Panel als <ResonatorPanel/> in foleys_gui_magic ein. */
class ResonatorPanelItem final : public foleys::GuiItem
{
public:
    FOLEYS_DECLARE_GUI_FACTORY (ResonatorPanelItem)

    ResonatorPanelItem (foleys::MagicGUIBuilder& builder, const juce::ValueTree& node);

    void update() override {}
    juce::Component* getWrappedComponent() override  { return panel.get(); }

private:
    std::unique_ptr<ResonatorPanel> panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResonatorPanelItem)
};

} // namespace pms
