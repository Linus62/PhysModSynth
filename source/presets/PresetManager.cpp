#include "PresetManager.h"

#include "BinaryData.h"
#include "Parameters.h"
#include "live/LiveFaust.h"

namespace pms
{

namespace
{
    const juce::Identifier presetTag { "PhysModPreset" };
    const juce::Identifier paramTag { "Param" };
    constexpr int formatVersion = 1;

    juce::RangedAudioParameter* findParameter (juce::AudioProcessor& processor, const juce::String& id)
    {
        for (auto* p : processor.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
                if (ranged->getParameterID() == id)
                    return ranged;

        return nullptr;
    }

    /** Controller-Einstellungen gehoeren zum Setup, nicht zum Klang: Sie werden mit dem
        DAW-Projekt gespeichert, aber von Presets weder geschrieben noch veraendert. */
    bool isPresetParameter (const juce::String& id)
    {
        return id != ids::mpe && id != ids::bendRange;
    }

    void setParameter (juce::RangedAudioParameter& param, float normalised)
    {
        if (juce::approximatelyEqual (param.getValue(), normalised))
            return;

        param.beginChangeGesture();
        param.setValueNotifyingHost (normalised);
        param.endChangeGesture();
    }
}

PresetManager::PresetManager (juce::AudioProcessor& p) : processor (p)
{
    refresh();
}

juce::File PresetManager::getUserPresetDirectory()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile (JucePlugin_Name)
               .getChildFile ("Presets");
}

void PresetManager::refresh()
{
    presets.clear();

    // Werks-Presets aus den einkompilierten Ressourcen
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        const juce::String original (BinaryData::getNamedResourceOriginalFilename (BinaryData::namedResourceList[i]));

        if (original.endsWithIgnoreCase (fileExtension))
            presets.add ({ original.upToLastOccurrenceOf (".", false, false), true, {}, BinaryData::namedResourceList[i] });
    }

    // User-Presets aus dem Benutzerverzeichnis
    auto files = getUserPresetDirectory().findChildFiles (juce::File::findFiles, false, juce::String ("*") + fileExtension);
    files.sort();

    for (const auto& file : files)
        presets.add ({ file.getFileNameWithoutExtension(), false, file, {} });

    sendChangeMessage();
}

int PresetManager::getCurrentIndex() const
{
    for (int i = 0; i < presets.size(); ++i)
        if (presets.getReference (i).name == currentName)
            return i;

    return -1;
}

void PresetManager::setCurrentName (const juce::String& name)
{
    if (currentName != name)
    {
        currentName = name;
        sendChangeMessage();
    }
}

//==============================================================================
bool PresetManager::loadPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, presets.size()))
        return false;

    const auto preset = presets[index];
    std::unique_ptr<juce::XmlElement> xml;

    if (preset.isFactory)
    {
        int size = 0;
        if (const auto* data = BinaryData::getNamedResource (preset.resourceName.toRawUTF8(), size))
            xml = juce::parseXML (juce::String::fromUTF8 (data, size));
    }
    else
    {
        xml = juce::parseXML (preset.file);
    }

    if (xml == nullptr || ! xml->hasTagName (presetTag))
        return false;

    applyXml (*xml);
    currentName = preset.name;
    sendChangeMessage();
    return true;
}

void PresetManager::step (int delta)
{
    if (presets.isEmpty())
        return;

    const auto current = getCurrentIndex();
    const auto next = current < 0 ? 0 : (current + delta + presets.size()) % presets.size();
    loadPreset (next);
}

bool PresetManager::saveUserPreset (const juce::String& name)
{
    auto cleanName = juce::File::createLegalFileName (name.trim());

    if (cleanName.isEmpty())
        return false;

    // Werks-Presets lassen sich nicht ueberschreiben: gleichnamige User-Presets
    // bekommen einen Zusatz, damit jeder Name in der Liste eindeutig bleibt.
    for (const auto& preset : presets)
        if (preset.isFactory && preset.name.equalsIgnoreCase (cleanName))
            cleanName << " (User)";

    const auto directory = getUserPresetDirectory();

    if (! directory.isDirectory() && directory.createDirectory().failed())
        return false;

    const auto xml = createXml (cleanName);

    if (! xml->writeTo (directory.getChildFile (cleanName + fileExtension)))
        return false;

    currentName = cleanName;
    refresh();
    return true;
}

bool PresetManager::deleteUserPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, presets.size()) || presets.getReference (index).isFactory)
        return false;

    if (! presets.getReference (index).file.deleteFile())
        return false;

    refresh();
    return true;
}

//==============================================================================
std::unique_ptr<juce::XmlElement> PresetManager::createXml (const juce::String& name) const
{
    auto xml = std::make_unique<juce::XmlElement> (presetTag);
    xml->setAttribute ("name", name);
    xml->setAttribute ("version", formatVersion);

    const auto& types = getResonatorTypes();

    for (auto* p : processor.getParameters())
    {
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (p);

        if (param == nullptr || ! isPresetParameter (param->getParameterID()))
            continue;

        const auto value = param->convertFrom0to1 (param->getValue());

        if (param->getParameterID() == ids::model)
        {
            // Resonator als ID speichern, nicht als Index
            // (Index hinter dem letzten festen Modell = Live-Modell; dessen Code steht nicht im Preset)
            const auto index = (size_t) juce::jlimit (0, (int) types.size(), juce::roundToInt (value));
            xml->setAttribute ("model", index < types.size() ? juce::String (types[index].id) : juce::String (LiveEngine::modelId));
            continue;
        }

        auto* child = xml->createNewChildElement (paramTag);
        child->setAttribute ("id", param->getParameterID());
        child->setAttribute ("value", (double) value);
    }

    if (onCreateXml)
        onCreateXml (*xml);

    return xml;
}

void PresetManager::applyXml (const juce::XmlElement& xml)
{
    const auto& types = getResonatorTypes();

    // Erst alles auf Default: Parameter, die im Preset fehlen (z.B. weil sie erst
    // spaeter eingefuehrt wurden), erhalten so einen definierten Wert.
    for (auto* p : processor.getParameters())
        if (auto* param = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (param->getParameterID() != ids::model && isPresetParameter (param->getParameterID())
                && xml.getChildByAttribute ("id", param->getParameterID()) == nullptr)
                setParameter (*param, param->getDefaultValue());

    for (auto* child : xml.getChildWithTagNameIterator (paramTag))
        if (auto* param = findParameter (processor, child->getStringAttribute ("id")))
            if (isPresetParameter (param->getParameterID()))
                setParameter (*param, param->convertTo0to1 ((float) child->getDoubleAttribute ("value")));

    if (auto* modelParam = findParameter (processor, ids::model))
    {
        const auto modelId = xml.getStringAttribute ("model").toStdString();

        for (size_t i = 0; i < types.size(); ++i)
            if (types[i].id == modelId)
                setParameter (*modelParam, modelParam->convertTo0to1 ((float) i));

        if (modelId == LiveEngine::modelId)
            setParameter (*modelParam, modelParam->convertTo0to1 ((float) types.size()));
    }

    if (onApplyXml)
        onApplyXml (xml);
}

} // namespace pms
