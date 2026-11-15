#include "ResonatorPanel.h"

#include "Parameters.h"
#include "PluginProcessor.h"

namespace pms
{

ResonatorPanel::ResonatorPanel (juce::AudioProcessorValueTreeState& s)
    : state (s),
      modelAttachment (*state.getParameter (ids::model), [this] (float value) { rebuild (juce::roundToInt (value)); })
{
    modelAttachment.sendInitialUpdate();
}

void ResonatorPanel::rebuild (int modelIndex)
{
    const auto& types = getResonatorTypes();

    if (! juce::isPositiveAndBelow (modelIndex, (int) types.size()))
        return;

    const auto& type = types[(size_t) modelIndex];
    description = juce::String::fromUTF8 (type.description.c_str());

    knobs.clear();

    for (const auto& p : type.params)
    {
        auto* knob = knobs.add (new Knob());

        knob->label.setText (juce::String (p.name), juce::dontSendNotification);
        knob->label.setJustificationType (juce::Justification::centred);
        knob->slider.setTooltip (juce::String::fromUTF8 (p.tooltip.c_str()));
        knob->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 18);

        addAndMakeVisible (knob->label);
        addAndMakeVisible (knob->slider);

        knob->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, getModelParamId (type, p), knob->slider);
    }

    applyColours();
    resized();
    repaint();
}

void ResonatorPanel::applyColours()
{
    // Die Farben werden von foleys_gui_magic am Panel gesetzt (siehe ResonatorPanelItem)
    // und hier an die dynamisch erzeugten Knoepfe weitergereicht.
    for (auto* knob : knobs)
    {
        for (auto id : { juce::Slider::rotarySliderFillColourId, juce::Slider::rotarySliderOutlineColourId, juce::Slider::thumbColourId })
            if (isColourSpecified (id))
                knob->slider.setColour (id, findColour (id));

        if (isColourSpecified (juce::Label::textColourId))
        {
            knob->label.setColour (juce::Label::textColourId, findColour (juce::Label::textColourId));
            knob->slider.setColour (juce::Slider::textBoxTextColourId, findColour (juce::Label::textColourId));
        }

        knob->slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    }
}

void ResonatorPanel::paint (juce::Graphics& g)
{
    g.setColour (findColour (juce::Label::textColourId).withAlpha (0.6f));
    g.setFont (juce::FontOptions (13.0f));
    g.drawText (description, getLocalBounds().removeFromTop (20), juce::Justification::centred);
}

void ResonatorPanel::resized()
{
    if (knobs.isEmpty())
        return;

    auto area = getLocalBounds();
    area.removeFromTop (24);

    const auto cellWidth = area.getWidth() / knobs.size();
    const auto labelHeight = 20, textBoxHeight = 18;
    const auto knobSize = juce::jmin (maxKnobSize, cellWidth - 8, area.getHeight() - labelHeight - textBoxHeight);

    for (auto* knob : knobs)
    {
        // Label, Knopf und Wertanzeige als Block vertikal zentrieren
        auto cell = area.removeFromLeft (cellWidth)
                        .withSizeKeepingCentre (juce::jmin (cellWidth, maxKnobSize + 24), labelHeight + knobSize + textBoxHeight);

        knob->label.setBounds (cell.removeFromTop (labelHeight));
        knob->slider.setBounds (cell);
    }
}

//==============================================================================
ResonatorPanelItem::ResonatorPanelItem (foleys::MagicGUIBuilder& builder, const juce::ValueTree& node) : foleys::GuiItem (builder, node)
{
    // Farben des Panels sind ueber magic.xml / den GUI-Editor einstellbar
    setColourTranslation ({ { "knob-fill", juce::Slider::rotarySliderFillColourId },
                            { "knob-outline", juce::Slider::rotarySliderOutlineColourId },
                            { "knob-thumb", juce::Slider::thumbColourId },
                            { "knob-text", juce::Label::textColourId } });

    if (auto* processor = dynamic_cast<PhysModSynthProcessor*> (builder.getMagicState().getProcessor()))
    {
        panel = std::make_unique<ResonatorPanel> (processor->getParameters());
        addAndMakeVisible (panel.get());
    }
}

} // namespace pms
