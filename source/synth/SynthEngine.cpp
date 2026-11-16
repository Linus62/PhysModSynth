#include "SynthEngine.h"

#include "Parameters.h"

namespace pms
{

SynthEngine::SynthEngine (juce::AudioProcessorValueTreeState& state) : effects (state)
{
    shared.model = state.getRawParameterValue (ids::model);
    shared.mpe = state.getRawParameterValue (ids::mpe);
    shared.spread = state.getRawParameterValue (ids::spread);
    bendRange = state.getRawParameterValue (ids::bendRange);
    masterGain = state.getRawParameterValue (ids::masterGain);

    for (const auto& type : getResonatorTypes())
    {
        std::vector<std::atomic<float>*> values;

        for (const auto& p : type.params)
            values.push_back (state.getRawParameterValue (getModelParamId (type, p)));

        shared.modelParams.push_back (std::move (values));
    }

    for (int i = 0; i < numVoices; ++i)
    {
        auto* voice = new ResonatorVoice (shared, monitors[(size_t) i], i);
        voices.push_back (voice);
        synth.addVoice (voice);     // synth uebernimmt den Besitz
    }

    synth.setVoiceStealingEnabled (true);
}

void SynthEngine::prepare (double sampleRate, int maxBlockSize)
{
    effects.prepare (sampleRate, maxBlockSize);
    live.prepare (sampleRate);

    synth.setCurrentPlaybackSampleRate (sampleRate);

    for (auto* voice : voices)
        voice->prepare (sampleRate);

    gain.reset (sampleRate, 0.02);
    gain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (masterGain->load()));

    updateMidiMode (true);
}

void SynthEngine::updateMidiMode (bool force)
{
    const bool mpe = shared.mpe->load() > 0.5f;
    const int range = juce::roundToInt (bendRange->load());

    if (! force && mpe == currentMpe && range == currentBendRange)
        return;

    currentMpe = mpe;
    currentBendRange = range;

    if (mpe)
    {
        // MPE Lower Zone: Kanal 1 = Master, Kanaele 2-16 = je eine Note.
        // Der Bend-Bereich pro Note muss zum Controller passen (Osmose: 48 Halbtoene).
        juce::MPEZoneLayout layout;
        layout.setLowerZone (15, range, 2);
        synth.setZoneLayout (layout);
    }
    else
    {
        // Klassisches MIDI: alle Kanaele, Pitch-Rad mit den ueblichen +-2 Halbtoenen
        synth.enableLegacyMode (2);
    }
}

void SynthEngine::process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi)
{
    updateMidiMode (false);

    // Neu uebersetzten Live-Code uebernehmen. Stimmen, die noch mit dem alten Satz klingen,
    // werden beendet - ihr Resonator wird gleich ausgemustert.
    if (auto* set = live.beginBlock(); set != shared.live)
    {
        for (auto* voice : voices)
            voice->dropLiveVoice();

        shared.live = set;
    }

    // MIDI-Controller fuer Regler des Live-Modells (die uebrigen bedient foleys_gui_magic)
    for (const auto metadata : midi)
        if (const auto message = metadata.getMessage(); message.isController())
            live.handleController (message.getControllerNumber(), (float) message.getControllerValue() / 127.0f);

    synth.renderNextBlock (buffer, midi, 0, buffer.getNumSamples());
    effects.process (buffer);

    gain.setTargetValue (juce::Decibels::decibelsToGain (masterGain->load()));
    gain.applyGain (buffer, buffer.getNumSamples());
}

} // namespace pms
