#include "ResonatorPanel.h"

#include "Parameters.h"
#include "PluginProcessor.h"

namespace pms
{

ResonatorPanel::ResonatorPanel (juce::AudioProcessorValueTreeState& s, LiveEngine& liveEngine)
    : state (s),
      live (liveEngine),
      modelAttachment (*state.getParameter (ids::model), [this] (float value) { rebuild (juce::roundToInt (value)); })
{
    live.addChangeListener (this);

    // Eigene Instrumente: Auswahl der .dsp-Dateien im Benutzerordner
    for (auto* b : { &addButton, &folderButton })
    {
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xFF2E333D));
        b->setColour (juce::TextButton::textColourOffId, juce::Colour (0xFFD8DCE2));
        addChildComponent (b);
    }

    instrumentBox.setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xFF2E333D));
    instrumentBox.setColour (juce::ComboBox::textColourId, juce::Colour (0xFFF2F2F2));
    instrumentBox.setColour (juce::ComboBox::outlineColourId, juce::Colour (0xFF3A404B));
    instrumentBox.setColour (juce::ComboBox::arrowColourId, juce::Colour (0xFFE0A030));
    instrumentBox.setTooltip (TRANS ("Your own instruments: the .dsp files in the folder") + " " + LiveEngine::getUserInstrumentFolder().getFullPathName());
    instrumentBox.onChange = [this] { instrumentChosen(); };
    addButton.setTooltip (TRANS ("Copy a .dsp file into the instruments folder and load it"));
    folderButton.setTooltip (TRANS ("Open the instruments folder in Explorer - new .dsp files there appear in the selection by themselves"));
    addButton.onClick = [this] { addInstrument(); };
    folderButton.onClick = []
    {
        const auto folder = LiveEngine::getUserInstrumentFolder();
        folder.createDirectory();
        folder.startAsProcess();
    };
    addChildComponent (instrumentBox);

    modelAttachment.sendInitialUpdate();
}

bool ResonatorPanel::isLive() const
{
    return currentModel == (int) getResonatorTypes().size();
}

void ResonatorPanel::updateInstrumentList()
{
    const auto files = LiveEngine::getUserInstruments();
    const auto current = live.getCurrentFile();

    if (files != instrumentFiles || instrumentBox.getNumItems() == 0)
    {
        instrumentFiles = files;
        instrumentBox.clear (juce::dontSendNotification);
        instrumentBox.addItem (TRANS ("- not saved -"), 1);
        instrumentBox.setItemEnabled (1, false);

        for (int i = 0; i < files.size(); ++i)
            instrumentBox.addItem (files[i].getFileNameWithoutExtension(), i + 2);
    }

    const auto index = instrumentFiles.indexOf (current);
    instrumentBox.setSelectedId (index >= 0 ? index + 2 : 1, juce::dontSendNotification);
}

void ResonatorPanel::instrumentChosen()
{
    const auto index = instrumentBox.getSelectedId() - 2;

    if (juce::isPositiveAndBelow (index, instrumentFiles.size()) && instrumentFiles[index] != live.getCurrentFile())
        live.loadFile (instrumentFiles[index]);
}

void ResonatorPanel::addInstrument()
{
    chooser = std::make_unique<juce::FileChooser> (TRANS ("Add Faust instrument"),
                                                   juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.dsp");

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safeThis = juce::Component::SafePointer<ResonatorPanel> (this)] (const juce::FileChooser& fc)
                          {
                              const auto source = fc.getResult();

                              if (safeThis == nullptr || ! source.existsAsFile())
                                  return;

                              const auto folder = LiveEngine::getUserInstrumentFolder();
                              folder.createDirectory();

                              // Liegt die Datei schon im Ordner, wird sie nur geladen
                              auto target = source.getParentDirectory() == folder ? source : folder.getChildFile (source.getFileName());

                              if (target != source)
                              {
                                  if (target.existsAsFile())
                                      target = folder.getNonexistentChildFile (source.getFileNameWithoutExtension(), ".dsp", false);

                                  source.copyFileTo (target);
                              }

                              safeThis->live.loadFile (target);
                              safeThis->updateInstrumentList();
                          });
}

ResonatorPanel::~ResonatorPanel()
{
    live.removeChangeListener (this);
}

void ResonatorPanel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    // Der Live-Code wurde neu uebersetzt: seine Regler koennen sich geaendert haben
    if (currentModel == (int) getResonatorTypes().size())
        rebuildLive();
}

ResonatorPanel::Knob* ResonatorPanel::addKnob (const ResonatorParam& p)
{
    auto* knob = knobs.add (new Knob());

    knob->label.setText (juce::String (p.name), juce::dontSendNotification);
    knob->label.setJustificationType (juce::Justification::centred);
    knob->slider.setTooltip (TRANS (juce::String::fromUTF8 (p.tooltip.c_str())));
    knob->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 18);

    addAndMakeVisible (knob->label);
    knob->slider.setLookAndFeel (&knobLookAndFeel);
    addAndMakeVisible (knob->slider);
    return knob;
}

void ResonatorPanel::rebuild (int modelIndex)
{
    const auto& types = getResonatorTypes();
    currentModel = modelIndex;

    if (modelIndex == (int) types.size())
    {
        rebuildLive();
        return;
    }

    if (! juce::isPositiveAndBelow (modelIndex, (int) types.size()))
        return;

    const auto& type = types[(size_t) modelIndex];
    description = TRANS (juce::String::fromUTF8 (type.description.c_str()));

    knobs.clear();

    for (const auto& p : type.params)
    {
        auto* knob = addKnob (p);
        knob->parameterId = getModelParamId (type, p);
        knob->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, knob->parameterId, knob->slider);
    }

    stopTimer();
    applyColours();
    resized();
    repaint();
}

// Regler des Live-Modells: keine Host-Parameter (die Parameterliste eines VST3 steht beim
// Laden fest), sondern direkt an die Werte der LiveEngine gebunden.
void ResonatorPanel::rebuildLive()
{
    knobs.clear();
    updateInstrumentList();

    if (const auto* program = live.getProgram())
    {
        description = TRANS (juce::String::fromUTF8 (program->description.c_str()));

        for (size_t i = 0; i < program->params.size(); ++i)
        {
            const auto& p = program->params[i];
            auto* knob = addKnob (p);
            knob->parameterId = juce::String (MidiMappings::livePrefix) + juce::String (p.id);

            juce::NormalisableRange<double> range ((double) p.min, juce::jmax ((double) p.max, (double) p.min + 1.0e-6));

            if (p.logScale)
                range.setSkewForCentre (std::sqrt ((double) p.min * (double) p.max));

            const auto span = p.max - p.min;
            knob->slider.setNormalisableRange (range);
            knob->slider.setNumDecimalPlacesToDisplay (span > 50.0f ? 1 : (span > 5.0f ? 2 : 3));
            knob->slider.setTextValueSuffix (p.unit.empty() ? juce::String() : " " + juce::String (p.unit));
            knob->slider.setDoubleClickReturnValue (true, (double) p.def);
            knob->slider.setValue ((double) live.getValue ((int) i), juce::dontSendNotification);

            auto* slider = &knob->slider;
            const int index = (int) i;
            knob->slider.onValueChange = [this, slider, index] { live.setValue (index, (float) slider->getValue()); };
        }
    }
    else
    {
        description = LiveEngine::isAvailable() ? TRANS ("Live model: no code compiled yet - the \"Faust Code\" button opens the editor")
                                                : TRANS ("Live model not available:") + " " + LiveEngine::getUnavailableReason();
    }

    // Die Werte koennen sich auch ohne das GUI aendern (MIDI-Controller): regelmaessig nachfuehren
    startTimerHz (20);

    applyColours();
    resized();
    repaint();
}

void ResonatorPanel::timerCallback()
{
    if (! isLive())
        return;

    // Ordner alle 2 s neu einlesen: dort abgelegte Dateien erscheinen ohne Neustart
    if (++timerTicks % 40 == 0)
        updateInstrumentList();

    if (live.getProgram() == nullptr)
        return;

    for (int i = 0; i < knobs.size(); ++i)
        if (auto* knob = knobs[i]; ! knob->slider.isMouseButtonDown())
            knob->slider.setValue ((double) live.getValue (i), juce::dontSendNotification);
}

juce::String ResonatorPanel::getParameterIdAt (juce::Point<int> position) const
{
    for (auto* knob : knobs)
        if (knob->label.getBounds().getUnion (knob->slider.getBounds()).contains (position))
            return knob->parameterId;

    return {};
}

void ResonatorPanel::KnobLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                                        float rotaryStartAngle, float rotaryEndAngle, juce::Slider& slider)
{
    const auto outline = slider.findColour (juce::Slider::rotarySliderOutlineColourId);
    const auto fill    = slider.findColour (juce::Slider::rotarySliderFillColourId);

    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (6.0f);
    const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;

    if (radius < 6.0f)
        return;

    const auto centre = bounds.getCentre();
    const auto lineW = juce::jlimit (2.5f, 4.0f, radius * 0.12f);
    const auto arcRadius = radius - lineW * 0.5f;
    const auto toAngle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
    const juce::PathStrokeType arcStroke (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::butt);

    // Hintergrund-Bogen und Wert-Bogen
    juce::Path track, value;
    track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, rotaryStartAngle, toAngle, true);
    g.setColour (outline);
    g.strokePath (track, arcStroke);
    g.setColour (fill);
    g.strokePath (value, arcStroke);

    // Knopf mit Verlauf und Rand (wie FoleysFinest)
    const auto knobRadius = juce::jmax (4.0f, arcRadius - lineW * 2.5f);
    g.setGradientFill (juce::ColourGradient (outline.brighter(), centre.x + lineW * 2.0f, centre.y - lineW * 4.0f,
                                             outline, centre.x + knobRadius, centre.y + knobRadius, true));
    g.fillEllipse (juce::Rectangle<float> (knobRadius * 2.0f, knobRadius * 2.0f).withCentre (centre));
    g.setColour (outline.brighter());
    g.drawEllipse (juce::Rectangle<float> (knobRadius * 1.7f, knobRadius * 1.7f).withCentre (centre), 1.5f);

    // Zeiger in der Fuellfarbe
    juce::Path pointer;
    pointer.startNewSubPath (centre.getPointOnCircumference (knobRadius * 0.8f, toAngle));
    pointer.lineTo (centre.getPointOnCircumference (knobRadius * 0.35f, toAngle));
    g.setColour (fill);
    g.strokePath (pointer, juce::PathStrokeType (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

std::vector<ResonatorPanel::KnobArea> ResonatorPanel::getKnobAreas() const
{
    std::vector<KnobArea> areas;

    for (auto* knob : knobs)
        if (knob->slider.isVisible())
            areas.push_back ({ knob->parameterId, knob->label.getText(), knob->slider.getBounds() });

    return areas;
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
    auto area = getLocalBounds();

    if (isLive())
        area.removeFromTop (instrumentRowHeight + 2);

    g.drawText (description, area.removeFromTop (20), juce::Justification::centred);
}

void ResonatorPanel::resized()
{
    auto area = getLocalBounds();

    for (auto* c : std::initializer_list<juce::Component*> { &instrumentBox, &addButton, &folderButton })
        c->setVisible (isLive());

    if (isLive())
    {
        auto row = area.removeFromTop (instrumentRowHeight).reduced (2, 1);
        folderButton.setBounds (row.removeFromRight (70));
        row.removeFromRight (4);
        addButton.setBounds (row.removeFromRight (110));
        row.removeFromRight (4);
        instrumentBox.setBounds (row);
        area.removeFromTop (2);
    }

    if (knobs.isEmpty())
        return;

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
        panel = std::make_unique<ResonatorPanel> (processor->getParameters(), processor->getLive());
        addAndMakeVisible (panel.get());
    }
}

juce::String ResonatorPanelItem::getControlledParameterID (juce::Point<int> position)
{
    // MIDI Learn: das Lern-Feld wurde auf einen der Knoepfe gezogen
    return panel != nullptr ? panel->getParameterIdAt (panel->getLocalPoint (this, position)) : juce::String();
}

} // namespace pms
