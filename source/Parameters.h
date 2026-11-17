#pragma once

#include "dsp/Resonator.h"

#include <juce_audio_processors/juce_audio_processors.h>

/*  Alle Plugin-Parameter an einer Stelle.

    - globale Parameter: feste IDs (siehe pms::ids)
    - Modell-Parameter:  werden aus den Resonator-Beschreibungen erzeugt,
                         ID = "<ModellId>_<ParamId>", z.B. "String_pluck_position"
*/
namespace pms
{
namespace ids
{
    inline const juce::String model      { "model" };       // Auswahl des Resonators
    inline const juce::String mpe        { "mpe" };         // MIDI-Modus: 0 = klassisch, 1 = MPE
    inline const juce::String bendRange  { "bendRange" };   // MPE-Pitch-Bend-Bereich pro Note in Halbtoenen
    inline const juce::String masterGain { "masterGain" };  // Ausgangspegel in dB

    // Effekte (Summe aller Stimmen) - siehe synth/Effects
    inline const juce::String bodyType      { "bodyType" };       // Korpus fuer die Body-Faltung (siehe synth/Body)
    inline const juce::String bodyMix       { "bodyMix" };
    inline const juce::String pan           { "pan" };            // -1 = links ... +1 = rechts
    inline const juce::String spread        { "spread" };         // Stimmen nach Tonhoehe im Stereobild verteilen
    inline const juce::String chorusRate    { "chorusRate" };
    inline const juce::String chorusDepth   { "chorusDepth" };
    inline const juce::String chorusMix     { "chorusMix" };
    inline const juce::String delayTime     { "delayTime" };
    inline const juce::String delayFeedback { "delayFeedback" };
    inline const juce::String delayMix      { "delayMix" };
    inline const juce::String reverbSize    { "reverbSize" };
    inline const juce::String reverbDamping { "reverbDamping" };
    inline const juce::String reverbMix     { "reverbMix" };
}

juce::String getModelParamId (const ResonatorType& type, const ResonatorParam& param);

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace pms
