#pragma once

#include "presets/PresetManager.h"

#include <foleys_gui_magic/foleys_gui_magic.h>

namespace pms
{

/** Preset-Leiste:  [<] [Auswahl ▾] [>] [Save] [Delete]  */
class PresetBar final : public juce::Component,
                        private juce::ChangeListener
{
public:
    explicit PresetBar (PresetManager& manager);
    ~PresetBar() override;

    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override  { updateFromManager(); }
    void updateFromManager();
    void showSaveDialog();
    void confirmDelete();

    PresetManager& presetManager;

    juce::TextButton previousButton { "<" }, nextButton { ">" }, saveButton { TRANS ("Save") }, deleteButton { TRANS ("Delete") };
    juce::ComboBox presetBox;
    std::unique_ptr<juce::AlertWindow> saveDialog;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetBar)
};

/** Bindet die PresetBar als <PresetBar/> in foleys_gui_magic ein. */
class PresetBarItem final : public foleys::GuiItem
{
public:
    FOLEYS_DECLARE_GUI_FACTORY (PresetBarItem)

    PresetBarItem (foleys::MagicGUIBuilder& builder, const juce::ValueTree& node);

    void update() override {}
    juce::Component* getWrappedComponent() override  { return presetBar.get(); }

private:
    std::unique_ptr<PresetBar> presetBar;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetBarItem)
};

} // namespace pms
