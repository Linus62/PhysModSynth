#pragma once

#include "dsp/Resonator.h"
#include "live/LiveFaust.h"

#include <foleys_gui_magic/foleys_gui_magic.h>

namespace pms
{

/** Zeigt die Drehknoepfe des gerade gewaehlten Resonators.

    Die Knoepfe werden aus der Modellbeschreibung erzeugt - ein neues Faust-Modell
    bekommt sein UI also automatisch, ohne dass hier etwas geaendert werden muss. */
class ResonatorPanel final : public juce::Component,
                             private juce::ChangeListener,
                             private juce::Timer
{
public:
    ResonatorPanel (juce::AudioProcessorValueTreeState& state, LiveEngine& live);
    ~ResonatorPanel() override;

    void resized() override;
    void paint (juce::Graphics&) override;
    void colourChanged() override       { applyColours(); }

    /** Fuer MIDI Learn: ID des Reglers an dieser Stelle (Host-Parameter oder "Live:<regler>"), sonst leer. */
    juce::String getParameterIdAt (juce::Point<int> position) const;

    /** Fuer die Anzeige beim MIDI Learn: Bereich, Regler-ID und Name jedes Knopfs. */
    struct KnobArea
    {
        juce::String parameterId, name;
        juce::Rectangle<int> bounds;        // Knopf mit Wertanzeige, in Koordinaten des Panels
    };
    std::vector<KnobArea> getKnobAreas() const;

private:
    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        juce::String parameterId;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void rebuild (int modelIndex);
    void rebuildLive();
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void applyColours();
    Knob* addKnob (const ResonatorParam& p);

    // Eigene Instrumente (nur beim Live-Modell sichtbar)
    void updateInstrumentList();
    void instrumentChosen();
    void addInstrument();
    bool isLive() const;

    static constexpr int maxKnobSize = 92;
    static constexpr int instrumentRowHeight = 28;

    juce::ComboBox instrumentBox;
    juce::TextButton addButton { TRANS ("Add...") }, folderButton { TRANS ("Folder") };
    juce::Array<juce::File> instrumentFiles;
    std::unique_ptr<juce::FileChooser> chooser;
    int timerTicks = 0;

    juce::AudioProcessorValueTreeState& state;
    LiveEngine& live;
    int currentModel = 0;
    /** Wie "FoleysFinest" der Effekt-Knoepfe, aber Bogen und Zeiger immer in der Fuellfarbe -
        foleys laesst bei kleinen Knoepfen den Bogen weg und malt den Zeiger grau. */
    struct KnobLookAndFeel final : public foleys::LookAndFeel
    {
        void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                               float rotaryStartAngle, float rotaryEndAngle, juce::Slider&) override;
    };

    KnobLookAndFeel knobLookAndFeel;            // vor `knobs`: lebt laenger als die Knoepfe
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

    juce::String getControlledParameterID (juce::Point<int> position) override;

    // Beim Ziehen des Lern-Felds keinen roten Text von foleys - die Anzeige macht MidiLearnOverlay
    void itemDragEnter (const juce::DragAndDropTarget::SourceDetails&) override {}

    ResonatorPanel* getPanel() const                { return panel.get(); }

    void update() override {}
    juce::Component* getWrappedComponent() override  { return panel.get(); }

private:
    std::unique_ptr<ResonatorPanel> panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResonatorPanelItem)
};

} // namespace pms
