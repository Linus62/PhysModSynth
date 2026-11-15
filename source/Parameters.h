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
}

juce::String getModelParamId (const ResonatorType& type, const ResonatorParam& param);

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace pms
