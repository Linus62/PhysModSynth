#include "PluginProcessor.h"

#include "BinaryData.h"
#include "Parameters.h"
#include "ui/FaustCodeView.h"
#include "ui/PresetBar.h"
#include "ui/ResonatorPanel.h"
#include "ui/ResonatorView.h"

namespace
{
    const juce::Identifier presetNameProperty { "presetName" };
}

PhysModSynthProcessor::PhysModSynthProcessor()
    : foleys::MagicProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "Parameters", pms::createParameterLayout()),
      engine (parameters),
      presetManager (*this)
{
    // Im Debug-Build kann das GUI live editiert und nach resources/magic.xml gespeichert werden
    FOLEYS_SET_SOURCE_PATH (__FILE__);

    magicState.setGuiValueTree (BinaryData::magic_xml, BinaryData::magic_xmlSize);

    // Datenquellen fuer <Plot source="..."/> und <Meter source="..."/> in magic.xml
    oscilloscope = magicState.createAndAddObject<foleys::MagicOscilloscope> ("waveform");
    analyser     = magicState.createAndAddObject<foleys::MagicAnalyser> ("spectrum");
    outputMeter  = magicState.createAndAddObject<foleys::MagicLevelSource> ("output");
}

//==============================================================================
void PhysModSynthProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);

    magicState.prepareToPlay (sampleRate, samplesPerBlock);
    outputMeter->setupSource (getTotalNumOutputChannels(), sampleRate, 500);
}

bool PhysModSynthProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void PhysModSynthProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    // Bildschirm-Keyboard des GUIs einmischen und MIDI-Learn bedienen
    magicState.processMidiBuffer (midi, buffer.getNumSamples(), true);

    engine.process (buffer, midi);

    oscilloscope->pushSamples (buffer);
    analyser->pushSamples (buffer);
    outputMeter->pushSamples (buffer);
}

//==============================================================================
void PhysModSynthProcessor::initialiseBuilder (foleys::MagicGUIBuilder& builder)
{
    builder.registerJUCEFactories();
    builder.registerJUCELookAndFeels();

    // Eigene Komponenten - in magic.xml als <PresetBar/>, <ResonatorView/> und <ResonatorPanel/> verwendbar
    builder.registerFactory ("PresetBar", &pms::PresetBarItem::factory);
    builder.registerFactory ("FaustCodeButton", &pms::FaustCodeButtonItem::factory);
    builder.registerFactory ("ResonatorView", &pms::ResonatorViewItem::factory);
    builder.registerFactory ("ResonatorPanel", &pms::ResonatorPanelItem::factory);
}

//==============================================================================
void PhysModSynthProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    magicState.getValueTree().setProperty (presetNameProperty, presetManager.getCurrentName(), nullptr);
    foleys::MagicProcessor::getStateInformation (destData);
}

void PhysModSynthProcessor::postSetStateInformation()
{
    const auto name = magicState.getValueTree().getProperty (presetNameProperty).toString();

    if (name.isNotEmpty())
        presetManager.setCurrentName (name);
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PhysModSynthProcessor();
}
