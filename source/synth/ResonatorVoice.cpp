#include "ResonatorVoice.h"

namespace pms
{

ResonatorVoice::ResonatorVoice (const SharedVoiceState& sharedState, VoiceMonitor& monitorToUse, int voiceIndexToUse)
    : shared (sharedState), monitor (monitorToUse), voiceIndex (voiceIndexToUse)
{
    for (const auto& type : getResonatorTypes())
        models.push_back (type.create());
}

void ResonatorVoice::prepare (double sampleRate)
{
    setCurrentSampleRate (sampleRate);
    silenceLimit = (int) (0.05 * sampleRate);

    for (auto& model : models)
        model->prepare (sampleRate);

    active = nullptr;
    keyDown = false;
    monitor.model.store (-1, std::memory_order_relaxed);
    monitor.level.store (0.0f, std::memory_order_relaxed);
}

//==============================================================================
void ResonatorVoice::noteStarted()
{
    // Das Modell wird beim Anschlag festgelegt; klingende Stimmen behalten ihres.
    // Index = Anzahl der festen Modelle bedeutet: das Live-Modell.
    activeIndex = (size_t) juce::jlimit (0, (int) models.size(), juce::roundToInt (shared.model->load()));
    activeIsLive = activeIndex == models.size();

    if (activeIsLive)
        active = shared.live != nullptr && voiceIndex < (int) shared.live->voices.size() ? shared.live->voices[(size_t) voiceIndex].get() : nullptr;
    else
        active = models[activeIndex].get();

    if (active == nullptr)
    {
        // Live-Modell gewaehlt, aber (noch) kein uebersetzter Code vorhanden: Stimme bleibt stumm
        keyDown = false;
        clearCurrentNote();
        return;
    }

    // Bewusst KEIN reset(): eine noch nachklingende Saite wird einfach erneut angeregt.
    velocity = getCurrentlyPlayingNote().noteOnVelocity.asUnsignedFloat();
    keyDown = true;
    silentSamples = 0;

    // Stereo-Position wie am Klavier: tiefe Toene links, hohe rechts (Mitte = c')
    notePan = juce::jlimit (-1.0f, 1.0f, (float) (getCurrentlyPlayingNote().initialNote - 60) / 30.0f);

    active->setGain (velocity);
    updateNoteControls();
    active->setGate (true);

    monitor.model.store ((int) activeIndex, std::memory_order_relaxed);
    monitor.noteOns.fetch_add (1, std::memory_order_relaxed);
}

void ResonatorVoice::noteStopped (bool allowTailOff)
{
    keyDown = false;

    if (active == nullptr)
    {
        clearCurrentNote();
        return;
    }

    active->setGate (false);

    if (! allowTailOff)
    {
        active->reset();
        finish();
    }
    // sonst: Ausklang laeuft in renderNextBlock() weiter, bis die Stimme still ist
}

void ResonatorVoice::notePressureChanged()   { updateNoteControls(); }
void ResonatorVoice::notePitchbendChanged()  { updateNoteControls(); }
void ResonatorVoice::noteTimbreChanged()     { updateNoteControls(); }

void ResonatorVoice::updateNoteControls()
{
    if (active == nullptr)
        return;

    const auto note = getCurrentlyPlayingNote();

    if (! note.isValid())
        return;

    // Frequenz enthaelt bereits Pitch-Bend bzw. den MPE-Glide pro Note
    active->setFrequency ((float) note.getFrequencyInHertz());
    active->setTimbre (note.timbre.asUnsignedFloat());

    const auto pressure = note.pressure.asUnsignedFloat();
    // Druck pro Note gibt es nur im MPE-Modus und dort nur auf den Noten-Kanaelen (2-16).
    // Das Bildschirm-Keyboard und einfache Keyboards senden auf Kanal 1 (MPE-Master-Kanal).
    const bool mpe = shared.mpe->load() > 0.5f && note.midiChannel != 1;

    // Ohne Druck pro Note blieben die Blasinstrumente stumm (der Druck ist der Atem).
    // Dann uebernimmt die Anschlagstaerke diese Rolle; Aftertouch kann den Wert
    // danach noch erhoehen.
    const auto effectivePressure = mpe ? pressure : (keyDown ? juce::jmax (velocity, pressure) : 0.0f);
    active->setPressure (effectivePressure);

    monitor.frequency.store ((float) note.getFrequencyInHertz(), std::memory_order_relaxed);
    monitor.channel.store (note.midiChannel, std::memory_order_relaxed);
    monitor.note.store (note.initialNote, std::memory_order_relaxed);
    monitor.timbre.store (note.timbre.asUnsignedFloat(), std::memory_order_relaxed);
    monitor.pressure.store (effectivePressure, std::memory_order_relaxed);
}

//==============================================================================
void ResonatorVoice::renderNextBlock (juce::AudioBuffer<float>& outputBuffer, int startSample, int numSamples)
{
    if (active == nullptr)
        return;

    // aktuelle Reglerwerte des Modells uebernehmen
    if (activeIsLive)
    {
        const auto& values = shared.live->values;

        for (int i = 0; i < active->getNumParams() && i < (int) values.size(); ++i)
            active->setParam (i, values[(size_t) i].load (std::memory_order_relaxed));
    }
    else
    {
        const auto& params = shared.modelParams[activeIndex];

        for (int i = 0; i < active->getNumParams(); ++i)
            active->setParam (i, params[(size_t) i]->load (std::memory_order_relaxed));
    }

    if (! keyDown)
    {
        active->setPressure (0.0f);
        monitor.pressure.store (0.0f, std::memory_order_relaxed);
    }

    const int modelChannels = juce::jmin (2, active->getNumOutputs());
    float* pointers[2] = { scratch[0], scratch[modelChannels > 1 ? 1 : 0] };

    // gleiche Leistung in jeder Position, in der Mitte unveraendert (Faktor 1)
    const auto angle = (notePan * shared.spread->load (std::memory_order_relaxed) + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
    const bool stereoOut = outputBuffer.getNumChannels() > 1;
    const float panGains[2] = { stereoOut ? std::cos (angle) * juce::MathConstants<float>::sqrt2 : 1.0f,
                                stereoOut ? std::sin (angle) * juce::MathConstants<float>::sqrt2 : 1.0f };

    while (numSamples > 0)
    {
        const int n = juce::jmin (numSamples, scratchSize);
        active->process (pointers, n);

        float peak = 0.0f;
        for (int ch = 0; ch < modelChannels; ++ch)
        {
            const auto range = juce::FloatVectorOperations::findMinAndMax (scratch[ch], n);
            peak = juce::jmax (peak, -range.getStart(), range.getEnd());
        }

        // Sicherheitsnetz: instabil gewordenes Modell stummschalten statt die DAW zu fluten
        if (! std::isfinite (peak) || peak > 16.0f)
        {
            active->reset();
            finish();
            return;
        }

        monitor.level.store (peak, std::memory_order_relaxed);

        for (int ch = 0; ch < outputBuffer.getNumChannels(); ++ch)
            outputBuffer.addFrom (ch, startSample, pointers[juce::jmin (ch, 1)], n, panGains[juce::jmin (ch, 1)]);

        // Ausklang: Stimme freigeben, sobald sie nach dem Loslassen still ist
        if (! keyDown)
        {
            silentSamples = peak < 1.0e-4f ? silentSamples + n : 0;

            if (silentSamples >= silenceLimit)
            {
                finish();
                return;
            }
        }

        startSample += n;
        numSamples -= n;
    }
}

void ResonatorVoice::dropLiveVoice()
{
    if (active != nullptr && activeIsLive)
    {
        keyDown = false;
        finish();
    }
}

void ResonatorVoice::finish()
{
    active = nullptr;
    monitor.model.store (-1, std::memory_order_relaxed);
    monitor.level.store (0.0f, std::memory_order_relaxed);
    clearCurrentNote();
}

} // namespace pms
