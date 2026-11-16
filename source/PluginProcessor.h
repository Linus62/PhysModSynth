#pragma once

#include "presets/PresetManager.h"
#include "synth/SynthEngine.h"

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

private:
    juce::AudioProcessorValueTreeState parameters;
    pms::SynthEngine engine;
    pms::PresetManager presetManager;

    // Signal-Visualisierung (gehoeren magicState)
    foleys::MagicPlotSource* oscilloscope = nullptr;
    foleys::MagicPlotSource* analyser = nullptr;
    foleys::MagicLevelSource* outputMeter = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhysModSynthProcessor)
};
