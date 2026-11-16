#include "PluginProcessor.h"

#include "BinaryData.h"
#include "Parameters.h"
#include "ui/FaustCodeView.h"
#include "ui/MidiLearn.h"
#include "ui/PresetBar.h"
#include "ui/ResonatorPanel.h"
#include "ui/ResonatorView.h"

namespace
{
    const juce::Identifier presetNameProperty { "presetName" };
    const juce::Identifier liveCodeProperty { "liveCode" };        // Faust-Code des Live-Modells (Entwurf)
    const juce::Identifier liveValuesProperty { "liveValues" };    // Reglerwerte des Live-Modells
    const juce::Identifier midiMappingsProperty { "midiMappings" };  // MIDI Learn: "cc=parameter;..."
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

    midiMappings = std::make_unique<pms::MidiMappings> (*this);

    // Live-Modell: Ausgangspunkt ist der Code der Saite. Uebersetzt wird erst, wenn das
    // Live-Modell gewaehlt wird - libfaust (38 MB) wird sonst gar nicht geladen.
    getLive().setDraft (getModelSource ("String"));

    liveModelAttachment = std::make_unique<juce::ParameterAttachment> (*parameters.getParameter (pms::ids::model), [this] (float value)
    {
        if (juce::roundToInt (value) == (int) pms::getResonatorTypes().size())
            getLive().ensureRunning();
    });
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
    builder.registerFactory ("MidiLearnBox", &pms::MidiLearnBoxItem::factory);
    builder.registerFactory ("ResonatorView", &pms::ResonatorViewItem::factory);
    builder.registerFactory ("ResonatorPanel", &pms::ResonatorPanelItem::factory);
}

//==============================================================================
void PhysModSynthProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    magicState.getValueTree().setProperty (presetNameProperty, presetManager.getCurrentName(), nullptr);
    magicState.getValueTree().setProperty (liveCodeProperty, getLive().getDraft(), nullptr);
    magicState.getValueTree().setProperty (liveValuesProperty, getLive().getValuesAsString(), nullptr);
    magicState.getValueTree().setProperty (midiMappingsProperty, midiMappings->toString(), nullptr);
    foleys::MagicProcessor::getStateInformation (destData);
}

void PhysModSynthProcessor::postSetStateInformation()
{
    const auto name = magicState.getValueTree().getProperty (presetNameProperty).toString();

    if (name.isNotEmpty())
        presetManager.setCurrentName (name);

    // MIDI-Zuordnungen: die Liste gehoert dem GUI-Framework und darf nur im Message-Thread geaendert werden
    if (magicState.getValueTree().hasProperty (midiMappingsProperty))
    {
        const auto mappingText = magicState.getValueTree().getProperty (midiMappingsProperty).toString();

        if (juce::MessageManager::getInstance()->isThisTheMessageThread())
            midiMappings->fromString (mappingText);
        else
            juce::MessageManager::callAsync ([weak = juce::WeakReference<PhysModSynthProcessor> (this), mappingText]
            {
                if (weak != nullptr)
                    weak->midiMappings->fromString (mappingText);
            });
    }

    // Live-Modell: Code vormerken; uebersetzt wird im Message-Thread und nur, wenn es gewaehlt ist
    const auto liveCode = magicState.getValueTree().getProperty (liveCodeProperty).toString();

    if (liveCode.isNotEmpty())
    {
        getLive().setValuesFromString (magicState.getValueTree().getProperty (liveValuesProperty).toString());
        getLive().restoreDraft (liveCode);

        if (juce::roundToInt (parameters.getRawParameterValue (pms::ids::model)->load()) == (int) pms::getResonatorTypes().size())
            getLive().ensureRunningLater();
    }
}

juce::String PhysModSynthProcessor::getModelSource (const juce::String& modelId)
{
    int size = 0;

    // Ressourcenname z.B. "Flute_dsp" fuer dsp/Flute.dsp
    if (const auto* data = BinaryData::getNamedResource ((modelId + "_dsp").toRawUTF8(), size))
        return juce::String::fromUTF8 (data, size);

    return {};
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PhysModSynthProcessor();
}
