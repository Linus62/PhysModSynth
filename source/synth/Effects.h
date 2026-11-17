#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "Body.h"

namespace pms
{

/** Effektkette hinter den Stimmen:  Body-Faltung -> Chorus -> Delay -> Reverb -> Pan.

    Alle Effekte arbeiten auf der Summe der Stimmen. Steht ein Mix-Regler auf 0, wird der
    Effekt uebersprungen (kostet nichts und laesst das Signal unveraendert).
    Die Stereo-Verteilung der einzelnen Stimmen ("Spread") passiert dagegen pro Stimme
    in ResonatorVoice. */
class Effects
{
public:
    explicit Effects (juce::AudioProcessorValueTreeState& state);

    void prepare (double sampleRate, int maxBlockSize);
    void process (juce::AudioBuffer<float>& buffer);

    BodyConvolution& getBody()                  { return body; }

private:
    void processChorus (juce::dsp::AudioBlock<float>& block);
    void processDelay (juce::dsp::AudioBlock<float>& block);
    void processReverb (juce::dsp::AudioBlock<float>& block);
    void processPan (juce::dsp::AudioBlock<float>& block);

    static constexpr float maxDelaySeconds = 2.0f;

    std::atomic<float>* pan = nullptr;
    std::atomic<float>* chorusRate = nullptr;
    std::atomic<float>* chorusDepth = nullptr;
    std::atomic<float>* chorusMix = nullptr;
    std::atomic<float>* delayTime = nullptr;
    std::atomic<float>* delayFeedback = nullptr;
    std::atomic<float>* delayMix = nullptr;
    std::atomic<float>* reverbSize = nullptr;
    std::atomic<float>* reverbDamping = nullptr;
    std::atomic<float>* reverbMix = nullptr;

    double sampleRate = 48000.0;
    juce::AudioBuffer<float> stereo;        // Arbeitspuffer, damit auch ein Mono-Ausgang funktioniert

    juce::dsp::Chorus<float> chorus;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> delay { 1 };
    juce::dsp::Reverb reverb;
    BodyConvolution body;

    juce::SmoothedValue<float> delaySamples, delayWet, panLeft, panRight;
    float delayDamping[2] {};               // Tiefpass in der Rueckkopplung: Echos werden dunkler
    bool chorusActive = false, delayActive = false, reverbActive = false;
};

} // namespace pms
