#include "Parameters.h"

namespace pms
{

juce::String getModelParamId (const ResonatorType& type, const ResonatorParam& param)
{
    return juce::String (type.id) + "_" + juce::String (param.id);
}

static std::unique_ptr<juce::AudioParameterFloat> createModelParameter (const ResonatorType& type, const ResonatorParam& p)
{
    juce::NormalisableRange<float> range (p.min, p.max);

    if (p.logScale)
        range.setSkewForCentre (std::sqrt (p.min * p.max));     // geometrische Mitte in Reglermitte

    const auto unit = juce::String (p.unit);
    const auto decimals = (p.max - p.min) > 50.0f ? 1 : ((p.max - p.min) > 5.0f ? 2 : 3);

    auto attributes = juce::AudioParameterFloatAttributes()
                          .withLabel (unit)
                          .withStringFromValueFunction ([decimals, unit] (float value, int)
                                                        {
                                                            return juce::String (value, decimals) + (unit.isEmpty() ? "" : " " + unit);
                                                        })
                          .withValueFromStringFunction ([] (const juce::String& text) { return text.getFloatValue(); });

    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { getModelParamId (type, p), 1 },
                                                        juce::String (p.name),
                                                        range,
                                                        juce::jlimit (p.min, p.max, p.def),
                                                        attributes);
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    const auto& types = getResonatorTypes();

    // ---- globale Parameter ----------------------------------------------------
    juce::StringArray modelNames;
    for (const auto& type : types)
        modelNames.add (juce::String (type.name));

    auto global = std::make_unique<juce::AudioProcessorParameterGroup> ("global", "Global", "|");

    global->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::model, 1 }, "Resonator", modelNames, 0));

    // Index 0 = klassisches MIDI, 1 = MPE (als Auswahl statt Bool: laesst Platz fuer weitere Modi)
    global->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::mpe, 1 }, "MIDI Mode",
                                                                    juce::StringArray { "Classic MIDI", "MPE" }, 1));

    global->addChild (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { ids::bendRange, 1 }, "MPE Bend Range", 1, 96, 48,
                                                                 juce::AudioParameterIntAttributes().withLabel ("st")));

    global->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids::masterGain, 1 }, "Gain",
                                                                   juce::NormalisableRange<float> (-60.0f, 12.0f, 0.1f, 2.0f), -6.0f,
                                                                   juce::AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::move (global));

    // ---- je Resonator eine Parameter-Gruppe -------------------------------------
    for (const auto& type : types)
    {
        auto group = std::make_unique<juce::AudioProcessorParameterGroup> (juce::String (type.id), juce::String (type.name), "|");

        for (const auto& p : type.params)
            group->addChild (createModelParameter (type, p));

        layout.add (std::move (group));
    }

    return layout;
}

} // namespace pms
