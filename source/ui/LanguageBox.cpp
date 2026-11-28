#include "LanguageBox.h"

#include "Language.h"

namespace pms
{

LanguageBoxItem::LanguageBoxItem (foleys::MagicGUIBuilder& builder, const juce::ValueTree& node) : foleys::GuiItem (builder, node)
{
    setColourTranslation ({ { "combo-background", juce::ComboBox::backgroundColourId },
                            { "combo-text", juce::ComboBox::textColourId },
                            { "combo-outline", juce::ComboBox::outlineColourId },
                            { "combo-arrow", juce::ComboBox::arrowColourId } });

    box.addItemList (lang::getChoiceNames(), 1);
    box.setSelectedItemIndex ((int) lang::getChoice(), juce::dontSendNotification);
    box.setTooltip (TRANS ("Language of the user interface. Auto follows the Windows language.") + "\n"
                    + TRANS ("Model and body names in the host (e.g. Cubase) change after the plugin is loaded again."));
    box.onChange = [this] { languageChosen(); };
    addAndMakeVisible (box);
}

void LanguageBoxItem::translateStandaloneWindow()
{
    if (! juce::JUCEApplicationBase::isStandaloneApp())
        return;

    auto* window = dynamic_cast<juce::DocumentWindow*> (getTopLevelComponent());

    if (window == nullptr)
        return;

    std::function<void (juce::Component&)> visit = [&] (juce::Component& c)
    {
        if (auto* button = dynamic_cast<juce::TextButton*> (&c))
            if (button->getButtonText() == "Options" || button->getProperties()["pmsOptions"])
            {
                button->getProperties().set ("pmsOptions", true);     // auch nach weiterem Umschalten wiederfinden
                button->setButtonText (TRANS ("Options"));
                return;
            }

        // Das Plugin-Fenster selbst nicht durchsuchen
        if (dynamic_cast<juce::AudioProcessorEditor*> (&c) != nullptr)
            return;

        for (auto* child : c.getChildren())
            visit (*child);
    };

    visit (*window);
}

void LanguageBoxItem::languageChosen()
{
    const auto choice = (lang::Choice) juce::jlimit (0, 2, box.getSelectedItemIndex());

    if (choice == lang::getChoice())
        return;

    lang::setChoice (choice);

    // Oberflaeche neu aufbauen - erst nach diesem Aufruf, denn dabei wird auch diese Auswahl ersetzt
    auto* editor = findParentComponentOfClass<foleys::MagicPluginEditor>();

    juce::MessageManager::callAsync ([safeEditor = juce::Component::SafePointer<foleys::MagicPluginEditor> (editor)]
    {
        if (auto* e = safeEditor.getComponent())
        {
            e->getGUIBuilder().updateComponents();
            e->resized();
        }
    });
}

} // namespace pms
