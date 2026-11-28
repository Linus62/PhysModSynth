#pragma once

#include <foleys_gui_magic/foleys_gui_magic.h>

namespace pms
{

/** Auswahl der Sprache (Auto / English / Deutsch) - in magic.xml als <LanguageBox/>.

    Beim Umschalten wird die ganze Oberflaeche neu aufgebaut, damit alle Texte wechseln.
    Namen, die der Host kennt (Modelle, Korpus in den Auswahl-Parametern), wechseln erst,
    wenn das Plugin neu geladen wird. */
class LanguageBoxItem final : public foleys::GuiItem
{
public:
    FOLEYS_DECLARE_GUI_FACTORY (LanguageBoxItem)

    LanguageBoxItem (foleys::MagicGUIBuilder& builder, const juce::ValueTree& node);

    void update() override {}
    juce::Component* getWrappedComponent() override  { return &box; }
    void parentHierarchyChanged() override          { translateStandaloneWindow(); }

private:
    void languageChosen();

    /** Standalone: der Knopf "Options" in der Titelleiste ist in JUCE fest beschriftet (kein TRANS) -
        hier nachtraeglich uebersetzen. Das Menue und der Dialog dahinter nutzen TRANS. */
    void translateStandaloneWindow();

    juce::ComboBox box;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LanguageBoxItem)
};

} // namespace pms
