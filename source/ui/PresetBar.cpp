#include "PresetBar.h"

#include "PluginProcessor.h"

#include <utility>

namespace pms
{

PresetBar::PresetBar (PresetManager& manager) : presetManager (manager)
{
    for (auto* button : { &previousButton, &nextButton, &saveButton, &deleteButton })
        addAndMakeVisible (button);

    addAndMakeVisible (presetBox);
    presetBox.setTextWhenNothingSelected ("Init");
    presetBox.setJustificationType (juce::Justification::centred);

    previousButton.onClick = [this] { presetManager.loadPrevious(); };
    nextButton.onClick     = [this] { presetManager.loadNext(); };
    saveButton.onClick     = [this] { showSaveDialog(); };
    deleteButton.onClick   = [this] { confirmDelete(); };

    presetBox.onChange = [this]
    {
        const auto index = presetBox.getSelectedId() - 1;

        if (index >= 0 && index != presetManager.getCurrentIndex())
            presetManager.loadPreset (index);
    };

    presetManager.addChangeListener (this);
    updateFromManager();
}

PresetBar::~PresetBar()
{
    presetManager.removeChangeListener (this);
}

void PresetBar::resized()
{
    auto area = getLocalBounds();
    const auto gap = 4;
    const auto square = area.getHeight();

    deleteButton.setBounds (area.removeFromRight (70));
    area.removeFromRight (gap);
    saveButton.setBounds (area.removeFromRight (80));
    area.removeFromRight (gap * 2);

    previousButton.setBounds (area.removeFromLeft (square));
    area.removeFromLeft (gap);
    nextButton.setBounds (area.removeFromRight (square));
    area.removeFromRight (gap);
    presetBox.setBounds (area);
}

void PresetBar::updateFromManager()
{
    const auto& presets = presetManager.getPresets();

    presetBox.clear (juce::dontSendNotification);

    bool headingFactory = false, headingUser = false;

    for (int i = 0; i < presets.size(); ++i)
    {
        const auto& preset = presets.getReference (i);

        if (preset.isFactory && ! std::exchange (headingFactory, true))
            presetBox.addSectionHeading (TRANS ("Factory"));

        if (! preset.isFactory && ! std::exchange (headingUser, true))
        {
            presetBox.addSeparator();
            presetBox.addSectionHeading (TRANS ("User"));
        }

        presetBox.addItem (preset.name, i + 1);
    }

    const auto current = presetManager.getCurrentIndex();

    if (current >= 0)
        presetBox.setSelectedId (current + 1, juce::dontSendNotification);
    else
        presetBox.setText (presetManager.getCurrentName(), juce::dontSendNotification);

    deleteButton.setEnabled (current >= 0 && ! presets.getReference (current).isFactory);
}

void PresetBar::showSaveDialog()
{
    saveDialog = std::make_unique<juce::AlertWindow> (TRANS ("Save preset"), TRANS ("Name of the preset:"), juce::MessageBoxIconType::NoIcon, this);
    saveDialog->addTextEditor ("name", presetManager.getCurrentName());
    saveDialog->addButton (TRANS ("Save"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    saveDialog->addButton (TRANS ("Cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));

    saveDialog->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis = juce::Component::SafePointer<PresetBar> (this)] (int result)
    {
        if (safeThis == nullptr)
            return;

        if (result == 1)
        {
            const auto name = safeThis->saveDialog->getTextEditorContents ("name");

            if (! safeThis->presetManager.saveUserPreset (name))
                juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                                  .withIconType (juce::MessageBoxIconType::WarningIcon)
                                                  .withTitle (TRANS ("Save preset"))
                                                  .withMessage (TRANS ("The preset could not be saved:") + "\n"
                                                                    + PresetManager::getUserPresetDirectory().getFullPathName())
                                                  .withButton ("OK", 1)
                                                  .withAssociatedComponent (safeThis.getComponent()),
                                              nullptr);
        }

        safeThis->saveDialog.reset();
    }), false);
}

void PresetBar::confirmDelete()
{
    const auto index = presetManager.getCurrentIndex();

    if (index < 0)
        return;

    const auto options = juce::MessageBoxOptions()
                             .withIconType (juce::MessageBoxIconType::QuestionIcon)
                             .withTitle (TRANS ("Delete preset"))
                             .withMessage (TRANS ("Really delete \"%1\"?").replace ("%1", presetManager.getCurrentName()))
                             .withButton (TRANS ("Delete"), 1)
                             .withButton (TRANS ("Cancel"), 0)
                             .withAssociatedComponent (this);

    juce::AlertWindow::showAsync (options, [safeThis = juce::Component::SafePointer<PresetBar> (this), index] (int result)
    {
        if (safeThis != nullptr && result == 1)
            safeThis->presetManager.deleteUserPreset (index);
    });
}

//==============================================================================
PresetBarItem::PresetBarItem (foleys::MagicGUIBuilder& builder, const juce::ValueTree& node) : foleys::GuiItem (builder, node)
{
    if (auto* processor = dynamic_cast<PhysModSynthProcessor*> (builder.getMagicState().getProcessor()))
    {
        presetBar = std::make_unique<PresetBar> (processor->getPresetManager());
        addAndMakeVisible (presetBar.get());
    }
}

} // namespace pms
