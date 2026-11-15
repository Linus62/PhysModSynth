#include "ResonatorVoice.h"

namespace pms
{

ResonatorVoice::ResonatorVoice (const SharedVoiceState& sharedState) : shared (sharedState)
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
}

//==============================================================================
void ResonatorVoice::noteStarted()
{
    // Das Modell wird beim Anschlag festgelegt; klingende Stimmen behalten ihres.
    activeIndex = (size_t) juce::jlimit (0, (int) models.size() - 1, juce::roundToInt (shared.model->load()));
    active = models[activeIndex].get();

    // Bewusst KEIN reset(): eine noch nachklingende Saite wird einfach erneut angeregt.
    velocity = getCurrentlyPlayingNote().noteOnVelocity.asUnsignedFloat();
    keyDown = true;
    silentSamples = 0;

    active->setGain (velocity);
    updateNoteControls();
    active->setGate (true);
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
    const bool mpe = shared.mpe->load() > 0.5f;

    // Ohne MPE gibt es keinen kontinuierlichen Druck pro Note. Damit druckgesteuerte
    // Modelle (Roehre) trotzdem klingen, uebernimmt die Anschlagstaerke diese Rolle;
    // Aftertouch kann den Wert danach noch erhoehen.
    active->setPressure (mpe ? pressure : (keyDown ? juce::jmax (velocity, pressure) : 0.0f));
}

//==============================================================================
void ResonatorVoice::renderNextBlock (juce::AudioBuffer<float>& outputBuffer, int startSample, int numSamples)
{
    if (active == nullptr)
        return;

    // aktuelle Reglerwerte des Modells uebernehmen
    const auto& params = shared.modelParams[activeIndex];

    for (int i = 0; i < active->getNumParams(); ++i)
        active->setParam (i, params[(size_t) i]->load (std::memory_order_relaxed));

    if (! keyDown)
        active->setPressure (0.0f);

    const int modelChannels = juce::jmin (2, active->getNumOutputs());
    float* pointers[2] = { scratch[0], scratch[modelChannels > 1 ? 1 : 0] };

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

        for (int ch = 0; ch < outputBuffer.getNumChannels(); ++ch)
            outputBuffer.addFrom (ch, startSample, pointers[juce::jmin (ch, 1)], n);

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

void ResonatorVoice::finish()
{
    active = nullptr;
    clearCurrentNote();
}

} // namespace pms
