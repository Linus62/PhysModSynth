#pragma once

#include <foleys_gui_magic/foleys_gui_magic.h>

class PhysModSynthProcessor;

namespace pms
{

/** Knopf "WAV..." im Body-Bereich: waehlt eine eigene Korpus-Impulsantwort und schaltet
    die Auswahl "Body" auf "WAV-Datei". Der Tooltip zeigt, was gerade geladen ist.
    In magic.xml als <BodyFileButton/> verwendbar. */
class BodyFileButtonItem final : public foleys::GuiItem,
                                 private juce::Timer
{
public:
    FOLEYS_DECLARE_GUI_FACTORY (BodyFileButtonItem)

    BodyFileButtonItem (foleys::MagicGUIBuilder& builder, const juce::ValueTree& node);

    void update() override {}
    juce::Component* getWrappedComponent() override  { return &button; }

private:
    void timerCallback() override;
    void chooseFile();

    PhysModSynthProcessor* processor = nullptr;
    juce::TextButton button { "WAV..." };
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BodyFileButtonItem)
};

} // namespace pms
