#pragma once

#include <foleys_gui_magic/foleys_gui_magic.h>

namespace pms
{

/** Zeigt den Faust-Quelltext des gewaehlten Resonators (nur lesen).

    Die .dsp-Dateien und voice.lib sind als Ressourcen einkompiliert - angezeigt wird also
    exakt der Stand, aus dem das Plugin gebaut wurde. Bearbeiten laesst sich der Code hier
    bewusst nicht: ein Modell wird beim Bauen uebersetzt, und die Parameterliste eines
    VST3 steht beim Laden fest (siehe README, "Einen neuen Resonator hinzufuegen"). */
class FaustCodeView final : public juce::Component
{
public:
    explicit FaustCodeView (juce::AudioProcessorValueTreeState& state);

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void showModel (int modelIndex);
    void showFile (const juce::String& fileName);

    juce::CodeDocument document;
    juce::CPlusPlusCodeTokeniser tokeniser;     // Faust-Syntax ist nah genug an C: Kommentare, Strings, Zahlen
    juce::CodeEditorComponent editor { document, &tokeniser };

    juce::TextButton modelButton, libraryButton { "voice.lib" }, copyButton { "Copy" };
    juce::Label hint;
    juce::String modelFile;

    juce::ParameterAttachment modelAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FaustCodeView)
};

/** Knopf "Faust Code", der den Quelltext in einem eigenen Fenster oeffnet.
    In magic.xml als <FaustCodeButton/> verwendbar. */
class FaustCodeButtonItem final : public foleys::GuiItem
{
public:
    FOLEYS_DECLARE_GUI_FACTORY (FaustCodeButtonItem)

    FaustCodeButtonItem (foleys::MagicGUIBuilder& builder, const juce::ValueTree& node);
    ~FaustCodeButtonItem() override;

    void update() override {}
    juce::Component* getWrappedComponent() override  { return &button; }

private:
    class Window;

    void toggleWindow();

    juce::TextButton button { "Faust Code" };
    juce::AudioProcessorValueTreeState* state = nullptr;
    std::unique_ptr<Window> window;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FaustCodeButtonItem)
};

} // namespace pms
