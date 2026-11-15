#pragma once

#include "dsp/Resonator.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace pms
{

/** Von allen Stimmen geteilte, vom Audio-Thread gelesene Parameterwerte. */
struct SharedVoiceState
{
    std::atomic<float>* model = nullptr;                         // Index des gewaehlten Resonators
    std::atomic<float>* mpe = nullptr;                           // MIDI-Modus, > 0.5: MPE
    std::vector<std::vector<std::atomic<float>*>> modelParams;   // [Modell][Parameter]
};

/** Eine polyphone Stimme. Haelt je Resonator-Typ eine fertig vorbereitete Instanz,
    damit der Wechsel des Modells ohne Speicherallokation im Audio-Thread moeglich ist. */
class ResonatorVoice final : public juce::MPESynthesiserVoice
{
public:
    explicit ResonatorVoice (const SharedVoiceState& sharedState);

    void prepare (double sampleRate);

    // juce::MPESynthesiserVoice
    void noteStarted() override;
    void noteStopped (bool allowTailOff) override;
    void notePressureChanged() override;
    void notePitchbendChanged() override;
    void noteTimbreChanged() override;
    void noteKeyStateChanged() override {}
    void renderNextBlock (juce::AudioBuffer<float>& outputBuffer, int startSample, int numSamples) override;
    bool isActive() const override  { return active != nullptr; }

private:
    void updateNoteControls();
    void finish();

    static constexpr int scratchSize = 256;

    const SharedVoiceState& shared;
    std::vector<std::unique_ptr<Resonator>> models;     // eine Instanz pro Resonator-Typ
    Resonator* active = nullptr;
    size_t activeIndex = 0;

    float velocity = 0.0f;
    bool keyDown = false;
    int silentSamples = 0;
    int silenceLimit = 2400;

    float scratch[2][scratchSize] {};
};

} // namespace pms
