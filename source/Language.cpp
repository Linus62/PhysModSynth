#include "Language.h"

#include "BinaryData.h"

#include <juce_data_structures/juce_data_structures.h>
#include <atomic>
#include <mutex>

namespace pms::lang
{

namespace
{
    std::mutex& settingsMutex()
    {
        static std::mutex m;
        return m;
    }

    juce::File getSettingsFile()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("PhysModSynth").getChildFile ("Settings.xml");
    }

    juce::PropertiesFile::Options settingsOptions()
    {
        juce::PropertiesFile::Options options;
        options.applicationName = "PhysModSynth";
        options.filenameSuffix = ".xml";
        options.storageFormat = juce::PropertiesFile::storeAsXML;
        return options;
    }

    std::atomic<int> active { -1 };     // gerade geladene Sprache: 0 = Englisch, 1 = Deutsch, -1 = noch nichts
    bool testOverride = false;

    bool resolve (Choice choice)
    {
        if (choice == Choice::automatic)
            return juce::SystemStats::getUserLanguage().startsWithIgnoreCase ("de")
                || juce::SystemStats::getDisplayLanguage().startsWithIgnoreCase ("de");

        return choice == Choice::german;
    }

    void load (bool german)
    {
        if (active.load() == (german ? 1 : 0))
            return;

        active = german ? 1 : 0;

        // Englisch = Text im Code, keine Uebersetzung noetig
        juce::LocalisedStrings::setCurrentMappings (german ? new juce::LocalisedStrings (getGermanTranslationFile(), false)
                                                           : nullptr);
    }
}

juce::String getGermanTranslationFile()
{
    int size = 0;

    if (const auto* data = BinaryData::getNamedResource ("de_txt", size))
        return juce::String::fromUTF8 (data, size);

    return {};
}

juce::StringArray getChoiceNames()
{
    // Absichtlich nicht uebersetzt: jeder findet seine Sprache
    return { "Auto", "English", "Deutsch" };
}

Choice getChoice()
{
    const std::scoped_lock lock (settingsMutex());
    juce::PropertiesFile settings (getSettingsFile(), settingsOptions());
    return (Choice) juce::jlimit (0, 2, settings.getIntValue ("language", 0));
}

void setChoice (Choice choice)
{
    {
        const std::scoped_lock lock (settingsMutex());
        juce::PropertiesFile settings (getSettingsFile(), settingsOptions());
        settings.setValue ("language", (int) choice);
        settings.saveIfNeeded();
    }

    testOverride = false;
    load (resolve (choice));
}

bool isGerman()
{
    if (active.load() < 0)
        initialise();

    return active.load() == 1;
}

void initialise()
{
    if (! testOverride)
        load (resolve (getChoice()));
}

void setForTests (Choice choice)
{
    testOverride = true;
    load (resolve (choice));
}

} // namespace pms::lang
