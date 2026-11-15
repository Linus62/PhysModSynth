#pragma once

#include "ResonatorVoice.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace pms
{

/** Polyphone MPE-Engine: verteilt MIDI auf die Stimmen und mischt sie zusammen. */
class SynthEngine
{
public:
    static constexpr int numVoices = 16;

    explicit SynthEngine (juce::AudioProcessorValueTreeState& state);

    void prepare (double sampleRate, int maxBlockSize);

    /** Addiert die Stimmen in den (vorher geloeschten) Buffer und wendet den Master-Gain an. */
    void process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi);

private:
    void updateMidiMode (bool force);

    SharedVoiceState shared;
    juce::MPESynthesiser synth;
    std::vector<ResonatorVoice*> voices;

    std::atomic<float>* bendRange = nullptr;
    std::atomic<float>* masterGain = nullptr;
    juce::SmoothedValue<float> gain;

    bool currentMpe = true;
    int currentBendRange = -1;
};

} // namespace pms
