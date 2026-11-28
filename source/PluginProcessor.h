#pragma once

#include "presets/PresetManager.h"
#include "synth/SynthEngine.h"
#include "ui/MidiLearn.h"

#include <foleys_gui_magic/foleys_gui_magic.h>

/*  Der Plugin-Prozessor verbindet die Schichten:

      Host (VST3) <-> Parameter (APVTS) <-> SynthEngine (MPE-Stimmen, Faust-Resonatoren)
                                         <-> PresetManager
                                         <-> GUI (foleys_gui_magic, Layout in resources/magic.xml)
*/
class PhysModSynthProcessor final : public foleys::MagicProcessor
{
public:
    PhysModSynthProcessor();

    // Audio
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    // GUI: eigene Komponenten bei foleys_gui_magic anmelden
    void initialiseBuilder (foleys::MagicGUIBuilder& builder) override;

    // Zustand (DAW-Projekt): Parameter speichert MagicProcessor, wir ergaenzen den Preset-Namen
    void getStateInformation (juce::MemoryBlock& destData) override;
    void postSetStateInformation() override;

    // Infos fuer den Host
    const juce::String getName() const override     { return JucePlugin_Name; }
    bool acceptsMidi() const override               { return true; }
    bool producesMidi() const override              { return false; }
    bool supportsMPE() const override               { return true; }
    double getTailLengthSeconds() const override    { return 20.0; }

    juce::AudioProcessorValueTreeState& getParameters()   { return parameters; }
    pms::PresetManager& getPresetManager()                { return presetManager; }
    std::span<const pms::VoiceMonitor> getVoiceMonitors() const   { return engine.getVoiceMonitors(); }
    juce::MidiKeyboardState& getKeyboardState()           { return magicState.getKeyboardState(); }   // Bildschirm-Keyboard
    pms::LiveEngine& getLive()                             { return engine.getLive(); }                 // Faust-Code zur Laufzeit
    pms::BodyConvolution& getBody()                        { return engine.getBody(); }                 // Korpus-Faltung

    // MIDI Learn: Controller -> Regler (siehe ui/MidiLearn)
    pms::MidiMappings& getMidiMappings()                  { return *midiMappings; }
    juce::ValueTree& getGuiSettings()                     { return magicState.getSettings(); }
    int getLastMidiController() const                     { return magicState.getLastController(); }
    void mapMidiController (int cc, const juce::String& parameterId)   { magicState.mapMidiController (cc, parameterId); }

    /** Zuletzt empfangene MIDI-Nachricht ausser Noten - zeigt beim MIDI Learn, was ein Controller
        wirklich sendet (z.B. Pitchbend statt CC im Mackie-Modus). Siehe pms::MidiActivity. */
    juce::uint32 getLastMidiActivity() const              { return lastMidiActivity.load(); }

    /** Faust-Quelltext eines fest eingebauten Modells (einkompilierte .dsp-Datei). */
    static juce::String getModelSource (const juce::String& modelId);

private:
    juce::AudioProcessorValueTreeState parameters;
    pms::SynthEngine engine;
    pms::PresetManager presetManager;

    // uebersetzt den Live-Code, sobald das Live-Modell gewaehlt wird (nicht schon beim Laden des Plugins)
    std::unique_ptr<juce::ParameterAttachment> liveModelAttachment;
    std::unique_ptr<pms::MidiMappings> midiMappings;
    std::atomic<juce::uint32> lastMidiActivity { 0 };

    JUCE_DECLARE_WEAK_REFERENCEABLE (PhysModSynthProcessor)

    // Signal-Visualisierung (gehoeren magicState)
    foleys::MagicPlotSource* oscilloscope = nullptr;
    foleys::MagicPlotSource* analyser = nullptr;
    foleys::MagicLevelSource* outputMeter = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhysModSynthProcessor)
};
