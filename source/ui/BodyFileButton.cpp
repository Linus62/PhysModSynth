#include "BodyFileButton.h"

#include "Parameters.h"
#include "PluginProcessor.h"

namespace pms
{

BodyFileButtonItem::BodyFileButtonItem (foleys::MagicGUIBuilder& builder, const juce::ValueTree& node) : foleys::GuiItem (builder, node)
{
    processor = dynamic_cast<PhysModSynthProcessor*> (builder.getMagicState().getProcessor());

    button.setColour (juce::TextButton::buttonColourId, juce::Colour (0xFF2E333D));
    button.setColour (juce::TextButton::textColourOffId, juce::Colour (0xFFD8DCE2));
    button.onClick = [this] { chooseFile(); };
    addAndMakeVisible (button);

    startTimerHz (2);
    timerCallback();
}

void BodyFileButtonItem::timerCallback()
{
    if (processor == nullptr)
        return;

    const auto status = processor->getBody().getStatus();
    button.setTooltip (TRANS ("Load your own body impulse response (WAV, AIFF, FLAC).") + "\n" + TRANS ("Loaded:") + " "
                       + (status.isNotEmpty() ? status : juce::String ("-")));
}

void BodyFileButtonItem::chooseFile()
{
    if (processor == nullptr)
        return;

    auto start = processor->getBody().getFile();

    if (! start.existsAsFile())
        start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);

    chooser = std::make_unique<juce::FileChooser> (TRANS ("Choose body impulse response"), start, "*.wav;*.aif;*.aiff;*.flac");

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safeThis = juce::Component::SafePointer<juce::Component> (this), this] (const juce::FileChooser& fc)
                          {
                              const auto file = fc.getResult();

                              if (safeThis == nullptr || ! file.existsAsFile())
                                  return;

                              processor->getBody().setFile (file);

                              // Auswahl "Body" auf "WAV-Datei" stellen; ist "Body Mix" noch 0, etwas aufdrehen
                              auto& parameters = processor->getParameters();

                              if (auto* type = parameters.getParameter (ids::bodyType))
                                  type->setValueNotifyingHost (type->convertTo0to1 ((float) BodyConvolution::fileType));

                              if (auto* mix = parameters.getParameter (ids::bodyMix); mix != nullptr && mix->getValue() < 0.01f)
                                  mix->setValueNotifyingHost (0.7f);

                              timerCallback();
                          });
}

} // namespace pms
