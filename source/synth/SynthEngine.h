#pragma once

#include "Effects.h"
#include "ResonatorVoice.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <span>

namespace pms
{

/** Polyphone MPE-Engine: verteilt MIDI auf die Stimmen und mischt sie zusammen. */
class SynthEngine
{
public:
    static constexpr int numVoices = 16;

    explicit SynthEngine (juce::AudioProcessorValueTreeState& state);

    void prepare (double sampleRate, int maxBlockSize);

    /** Addiert die Stimmen in den (vorher geloeschten) Buffer, dann Effekte und Master-Gain. */
    void process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi);

    /** Zustand der Stimmen fuer die animierte Darstellung im GUI. */
    std::span<const VoiceMonitor> getVoiceMonitors() const   { return monitors; }

    /** Das Live-Modell: Faust-Code, der im laufenden Plugin uebersetzt wird. */
    LiveEngine& getLive()                                    { return live; }

    /** Body-Faltung (Korpus) im Effektteil. */
    BodyConvolution& getBody()                               { return effects.getBody(); }

private:
    void updateMidiMode (bool force);

    SharedVoiceState shared;
    std::array<VoiceMonitor, numVoices> monitors;
    juce::MPESynthesiser synth;
    std::vector<ResonatorVoice*> voices;
    Effects effects;
    LiveEngine live { numVoices };

    std::atomic<float>* bendRange = nullptr;
    std::atomic<float>* masterGain = nullptr;
    juce::SmoothedValue<float> gain;

    bool currentMpe = true;
    int currentBendRange = -1;
};

} // namespace pms
