#pragma once

#include "live/LiveFaust.h"
#include "FaustDiagramView.h"

#include <foleys_gui_magic/foleys_gui_magic.h>

class PhysModSynthProcessor;

namespace pms
{

/** Fenster mit dem Faust-Quelltext des gewaehlten Resonators.

    Feste Modelle: nur Anzeige (einkompilierte .dsp-Datei). Ein Knopf uebernimmt den Code
    ins Live-Modell.

    Live-Modell: der Code ist bearbeitbar und wird kurz nach dem letzten Tastendruck
    uebersetzt. Darunter steht die Ausgabe des Compilers. Solange der Code Fehler hat,
    klingt die letzte Version weiter, die sich uebersetzen liess - "Zurueck" holt die
    jeweils vorherige wieder in den Editor. */
class FaustCodeView final : public juce::Component,
                            private juce::CodeDocument::Listener,
                            private juce::ChangeListener,
                            private juce::Timer
{
public:
    explicit FaustCodeView (PhysModSynthProcessor& processor);
    ~FaustCodeView() override;

    void resized() override;
    void paint (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;

    /** Wird das Blockdiagramm neben dem Code gezeigt? (gilt fuer alle Fenster, bis zum Programmende) */
    static bool isDiagramShownByDefault();
    FaustDiagramView& getDiagramView()      { return diagram; }

private:
    enum class Shown { model, library };

    void showModel (int modelIndex);
    void showLibrary();
    void setEditorText (const juce::String& text);
    void updateLiveStatus();
    bool isLive() const;

    // Bearbeiten
    void codeDocumentTextInserted (const juce::String&, int) override   { documentEdited(); }
    void codeDocumentTextDeleted (int, int) override                    { documentEdited(); }
    void documentEdited();
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    // Knoepfe
    void editInLiveModel();
    void showTemplateMenu();
    void revert();
    void save();
    void saveAs();
    void jumpToErrorLine();

    // Blockdiagramm neben dem Code
    void setDiagramShown (bool shouldShow);
    void updateDiagram();

    PhysModSynthProcessor& processor;
    LiveEngine& live;

    juce::CodeDocument document;
    juce::CPlusPlusCodeTokeniser tokeniser;     // Faust-Syntax ist nah genug an C: Kommentare, Strings, Zahlen
    juce::CodeEditorComponent editor { document, &tokeniser };
    juce::TextEditor output;                    // Ausgabe des Compilers

    juce::TextButton modelButton, libraryButton { "voice.lib" }, copyButton { TRANS ("Copy") };
    juce::TextButton editLiveButton { TRANS ("Edit in live model") };
    juce::TextButton templateButton { TRANS ("Template...") }, revertButton { TRANS ("Back") }, saveButton { TRANS ("Save") }, saveAsButton { TRANS ("Save as...") };
    juce::TextButton errorLineButton;
    juce::TextButton diagramButton { TRANS ("Diagram") };
    juce::Label hint;

    FaustDiagramView diagram;
    juce::StretchableLayoutManager splitLayout;
    juce::StretchableLayoutResizerBar splitBar { &splitLayout, 1, true };

    int modelIndex = 0;
    Shown shown = Shown::model;
    bool settingText = false;                   // Text wird programmatisch gesetzt -> nicht als Bearbeitung werten
    int errorLine = 0;
    std::unique_ptr<juce::FileChooser> fileChooser;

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
    PhysModSynthProcessor* processor = nullptr;
    std::unique_ptr<Window> window;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FaustCodeButtonItem)
};

} // namespace pms
