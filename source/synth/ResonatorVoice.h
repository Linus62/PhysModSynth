#pragma once

#include "dsp/Resonator.h"
#include "live/LiveFaust.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>

namespace pms
{

/** Von allen Stimmen geteilte, vom Audio-Thread gelesene Parameterwerte. */
struct SharedVoiceState
{
    std::atomic<float>* model = nullptr;                         // Index des gewaehlten Resonators
    std::atomic<float>* mpe = nullptr;                           // MIDI-Modus, > 0.5: MPE
    std::atomic<float>* spread = nullptr;                        // 0..1: Stimmen nach Tonhoehe im Stereobild verteilen
    std::vector<std::vector<std::atomic<float>*>> modelParams;   // [Modell][Parameter]

    // Live-Modell (Faust-Code, zur Laufzeit uebersetzt): Auswahl-Index = Anzahl der festen Modelle.
    // Der Zeiger wird nur vom Audio-Thread am Blockanfang gesetzt (SynthEngine::process).
    LiveVoiceSet* live = nullptr;
};

/** Was eine Stimme gerade tut - vom Audio-Thread geschrieben, vom GUI gelesen
    (animierte Darstellung in ui/ResonatorView). */
struct VoiceMonitor
{
    std::atomic<int>   model { -1 };          // Index des klingenden Resonators, -1 = Stimme frei
    std::atomic<int>   noteOns { 0 };         // zaehlt die Anschlaege (GUI erkennt daran einen neuen Anschlag)
    std::atomic<float> frequency { 0.0f };    // Hz, inkl. Pitch-Bend
    std::atomic<float> pressure { 0.0f };     // 0..1, wie er beim Modell ankommt
    std::atomic<float> level { 0.0f };        // Spitzenpegel des letzten Blocks
    std::atomic<int>   channel { 0 };         // MIDI-Kanal der Note (MPE: 2-16, Kanal 1 = Master)
    std::atomic<int>   note { 0 };            // angeschlagene Taste (ohne Bend)
    std::atomic<float> timbre { 0.5f };       // 0..1 (MPE-Y / CC74)
};

/** Eine polyphone Stimme. Haelt je Resonator-Typ eine fertig vorbereitete Instanz,
    damit der Wechsel des Modells ohne Speicherallokation im Audio-Thread moeglich ist. */
class ResonatorVoice final : public juce::MPESynthesiserVoice
{
public:
    ResonatorVoice (const SharedVoiceState& sharedState, VoiceMonitor& monitorToUse, int voiceIndexToUse);

    /** Der Satz Live-Stimmen wird gleich ausgetauscht: eine klingende Live-Stimme sofort beenden. */
    void dropLiveVoice();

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
    VoiceMonitor& monitor;
    std::vector<std::unique_ptr<Resonator>> models;     // eine Instanz pro Resonator-Typ
    Resonator* active = nullptr;
    size_t activeIndex = 0;
    const int voiceIndex;
    bool activeIsLive = false;

    float velocity = 0.0f;
    float notePan = 0.0f;                               // -1..1 aus der Tonhoehe, wird mit "Spread" skaliert
    bool keyDown = false;
    int silentSamples = 0;
    int silenceLimit = 2400;

    float scratch[2][scratchSize] {};
};

} // namespace pms
