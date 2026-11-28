#include "Parameters.h"

#include "Language.h"
#include "live/LiveFaust.h"
#include "synth/Body.h"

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
    lang::initialise();     // Auswahl-Texte (Modelle, Korpus ...) in der gewaehlten Sprache

    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    const auto& types = getResonatorTypes();

    // ---- globale Parameter ----------------------------------------------------
    juce::StringArray modelNames;
    for (const auto& type : types)
        modelNames.add (TRANS (juce::String (type.name)));

    // Letzter Eintrag: Faust-Code, der im laufenden Plugin uebersetzt wird (siehe live/LiveFaust.h)
    modelNames.add (TRANS (LiveEngine::modelName));

    auto global = std::make_unique<juce::AudioProcessorParameterGroup> ("global", "Global", "|");

    global->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::model, 1 }, "Resonator", modelNames, 0));

    // Index 0 = klassisches MIDI, 1 = MPE (als Auswahl statt Bool: laesst Platz fuer weitere Modi)
    global->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::mpe, 1 }, "MIDI Mode",
                                                                    juce::StringArray { TRANS ("Classic MIDI"), "MPE" }, 1));

    global->addChild (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { ids::bendRange, 1 }, "MPE Bend Range", 1, 96, 48,
                                                                 juce::AudioParameterIntAttributes().withLabel ("st")));

    global->addChild (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids::masterGain, 1 }, "Gain",
                                                                   juce::NormalisableRange<float> (-60.0f, 12.0f, 0.1f, 2.0f), -6.0f,
                                                                   juce::AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::move (global));

    // ---- Effekte ----------------------------------------------------------------
    // Alle Mix-Regler stehen auf 0: ohne Zutun klingt das Plugin wie ohne Effekte,
    // und aeltere Presets (ohne diese Parameter) bleiben unveraendert.
    auto fx = std::make_unique<juce::AudioProcessorParameterGroup> ("fx", "Effects", "|");

    auto addFx = [&fx] (const juce::String& id, const juce::String& name, juce::NormalisableRange<float> range, float def, const juce::String& unit = {})
    {
        const int decimals = 2;
        fx->addChild (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, range, def,
            juce::AudioParameterFloatAttributes()
                .withLabel (unit)
                .withStringFromValueFunction ([decimals, unit] (float value, int) { return juce::String (value, decimals) + (unit.isEmpty() ? "" : " " + unit); })
                .withValueFromStringFunction ([] (const juce::String& text) { return text.getFloatValue(); })));
    };

    const juce::NormalisableRange<float> unipolar (0.0f, 1.0f, 0.001f);
    juce::NormalisableRange<float> delayRange (0.02f, 2.0f, 0.001f);
    delayRange.setSkewForCentre (0.35f);
    juce::NormalisableRange<float> rateRange (0.05f, 8.0f, 0.01f);
    rateRange.setSkewForCentre (1.0f);

    // Body-Faltung (zuerst in der Kette)
    fx->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::bodyType, 1 }, "Body",
                                                                BodyConvolution::getTypeNames (true), 0));
    addFx (ids::bodyMix,       "Body Mix",        unipolar, 0.0f);
    addFx (ids::pan,           "Pan",             { -1.0f, 1.0f, 0.001f }, 0.0f);
    addFx (ids::spread,        "Spread",          unipolar, 0.0f);
    addFx (ids::chorusRate,    "Chorus Rate",     rateRange, 0.8f, "Hz");
    addFx (ids::chorusDepth,   "Chorus Depth",    unipolar, 0.3f);
    addFx (ids::chorusMix,     "Chorus Mix",      unipolar, 0.0f);
    addFx (ids::delayTime,     "Delay Time",      delayRange, 0.35f, "s");
    addFx (ids::delayFeedback, "Delay Feedback",  { 0.0f, 0.95f, 0.001f }, 0.35f);
    addFx (ids::delayMix,      "Delay Mix",       unipolar, 0.0f);
    addFx (ids::reverbSize,    "Reverb Size",     unipolar, 0.6f);
    addFx (ids::reverbDamping, "Reverb Damping",  unipolar, 0.4f);
    addFx (ids::reverbMix,     "Reverb Mix",      unipolar, 0.0f);
    layout.add (std::move (fx));

    // ---- je Resonator eine Parameter-Gruppe -------------------------------------
    for (const auto& type : types)
    {
        auto group = std::make_unique<juce::AudioProcessorParameterGroup> (juce::String (type.id), TRANS (juce::String (type.name)), "|");

        for (const auto& p : type.params)
            group->addChild (createModelParameter (type, p));

        layout.add (std::move (group));
    }

    return layout;
}

} // namespace pms
