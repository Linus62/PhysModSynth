#include "FaustCodeView.h"

#include "BinaryData.h"
#include "Parameters.h"
#include "PluginProcessor.h"

namespace pms
{

namespace
{
    const juce::Colour background { 0xFF14171C };
    const juce::Colour panel      { 0xFF22262E };
    const juce::Colour accent     { 0xFFE0A030 };
    const juce::Colour text       { 0xFFD8DCE2 };
    const juce::Colour dimText    { 0xFF8E96A3 };
    const juce::Colour good       { 0xFF7FBF7A };
    const juce::Colour bad        { 0xFFE8736B };

    const int compileDelayMs = 600;             // so lange nach dem letzten Tastendruck wird uebersetzt
    const int wideWindowWidth = 1480;           // Fensterbreite mit Diagramm

    bool diagramShown = true;                   // Diagramm neben dem Code (merkt sich die letzte Wahl)

    juce::String loadLibrarySource()
    {
        int size = 0;

        if (const auto* data = BinaryData::getNamedResource ("voice_lib", size))
            return juce::String::fromUTF8 (data, size);

        return "// voice.lib ist nicht einkompiliert.\n";
    }

    /** Zeilennummer aus einer Meldung des Faust-Compilers, z.B. "Live:75 : ERROR : ..." (0 = keine). */
    int findErrorLine (const juce::String& message)
    {
        const auto afterName = message.fromFirstOccurrenceOf ("Live:", false, false);
        return afterName.isNotEmpty() ? afterName.getIntValue() : 0;
    }
}

//==============================================================================
FaustCodeView::FaustCodeView (PhysModSynthProcessor& p)
    : processor (p),
      live (p.getLive()),
      modelAttachment (*p.getParameters().getParameter (ids::model), [this] (float value) { showModel (juce::roundToInt (value)); })
{
    editor.setLineNumbersShown (true);
    editor.setScrollbarThickness (10);
    editor.setTabSize (4, true);
    editor.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 14.0f, juce::Font::plain));

    editor.setColour (juce::CodeEditorComponent::backgroundColourId, background);
    editor.setColour (juce::CodeEditorComponent::defaultTextColourId, text);
    editor.setColour (juce::CodeEditorComponent::lineNumberBackgroundId, panel);
    editor.setColour (juce::CodeEditorComponent::lineNumberTextId, dimText);
    editor.setColour (juce::CodeEditorComponent::highlightColourId, accent.withAlpha (0.35f));
    editor.setColour (juce::CaretComponent::caretColourId, accent);

    // Farben fuer die Token-Typen des C++-Tokenisers
    juce::CodeEditorComponent::ColourScheme scheme;
    scheme.set ("Error", text);
    scheme.set ("Comment", juce::Colour (0xFF6F9A6A));
    scheme.set ("Keyword", juce::Colour (0xFF4C8DD6));
    scheme.set ("Operator", juce::Colour (0xFFB8C0CC));
    scheme.set ("Identifier", text);
    scheme.set ("Integer", accent);
    scheme.set ("Float", accent);
    scheme.set ("String", juce::Colour (0xFFD69A6A));
    scheme.set ("Bracket", juce::Colour (0xFFB8C0CC));
    scheme.set ("Punctuation", juce::Colour (0xFFB8C0CC));
    scheme.set ("Preprocessor Text", dimText);
    editor.setColourScheme (scheme);

    output.setMultiLine (true, true);
    output.setReadOnly (true);
    output.setCaretVisible (false);
    output.setScrollbarsShown (true);
    output.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain));
    output.setColour (juce::TextEditor::backgroundColourId, background);
    output.setColour (juce::TextEditor::outlineColourId, panel);
    output.setColour (juce::TextEditor::focusedOutlineColourId, panel);

    for (auto* b : { &modelButton, &libraryButton, &copyButton, &editLiveButton, &templateButton, &revertButton, &saveButton, &saveAsButton, &errorLineButton, &diagramButton })
    {
        b->setColour (juce::TextButton::buttonColourId, panel);
        b->setColour (juce::TextButton::buttonOnColourId, accent);
        b->setColour (juce::TextButton::textColourOffId, text);
        b->setColour (juce::TextButton::textColourOnId, background);
        addChildComponent (b);
    }

    modelButton.setTooltip (TRANS ("Faust code of the selected resonator"));
    libraryButton.setTooltip (TRANS ("The voice interface as a library (freq, gain, gate, pressure, timbre)"));
    copyButton.setTooltip (TRANS ("Copy the whole text to the clipboard, e.g. for the Faust IDE (faustide.grame.fr)"));
    editLiveButton.setTooltip (TRANS ("Copies this code into the live model and selects it. The built-in model stays unchanged."));
    templateButton.setTooltip (TRANS ("Load the code of a built-in model into the editor as a starting point"));
    revertButton.setTooltip (TRANS ("Restore the previous version that compiled"));
    saveButton.setTooltip (TRANS ("Save to the file the code came from (Ctrl+S)"));
    saveAsButton.setTooltip (TRANS ("Save under a new name - in the folder for your own instruments it appears in the selection"));
    errorLineButton.setTooltip (TRANS ("Jump to the line the compiler complains about"));
    errorLineButton.setColour (juce::TextButton::textColourOffId, bad);

    modelButton.onClick = [this] { showModel (modelIndex); };
    libraryButton.onClick = [this] { showLibrary(); };
    copyButton.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (document.getAllContent()); };
    editLiveButton.onClick = [this] { editInLiveModel(); };
    templateButton.onClick = [this] { showTemplateMenu(); };
    revertButton.onClick = [this] { revert(); };
    saveButton.onClick = [this] { save(); };
    saveAsButton.onClick = [this] { saveAs(); };
    errorLineButton.onClick = [this] { jumpToErrorLine(); };

    diagramButton.setTooltip (TRANS ("Show the block diagram of the code next to it (like \"faust -svg\" or the Faust IDE)"));
    diagramButton.setClickingTogglesState (true);
    diagramButton.onClick = [this] { setDiagramShown (diagramButton.getToggleState()); };
    diagramButton.setVisible (true);

    // Code | Trennbalken | Diagramm - der Balken laesst sich ziehen
    splitLayout.setItemLayout (0, 250, -1.0, -0.45);
    splitLayout.setItemLayout (1, 6, 6, 6);
    splitLayout.setItemLayout (2, 250, -1.0, -0.55);
    addChildComponent (splitBar);
    addChildComponent (diagram);

    hint.setColour (juce::Label::textColourId, dimText);
    hint.setFont (juce::FontOptions (13.0f));
    hint.setJustificationType (juce::Justification::centredRight);
    hint.setMinimumHorizontalScale (0.7f);

    modelButton.setVisible (true);
    libraryButton.setVisible (true);
    copyButton.setVisible (true);
    addAndMakeVisible (hint);
    addAndMakeVisible (editor);
    addChildComponent (output);

    document.addListener (this);
    live.addChangeListener (this);
    modelAttachment.sendInitialUpdate();
    setDiagramShown (diagramShown);
}

bool FaustCodeView::isDiagramShownByDefault()
{
    return diagramShown;
}

void FaustCodeView::setDiagramShown (bool shouldShow)
{
    diagramShown = shouldShow;
    diagramButton.setToggleState (shouldShow, juce::dontSendNotification);
    diagram.setVisible (shouldShow);
    splitBar.setVisible (shouldShow);

    // Das Fenster verbreitern, damit Code und Diagramm Platz haben
    if (auto* window = findParentComponentOfClass<juce::DocumentWindow>(); window != nullptr && shouldShow && window->getWidth() < wideWindowWidth - 100)
    {
        const auto screen = juce::Desktop::getInstance().getDisplays().getDisplayForRect (window->getScreenBounds());
        const auto maxWidth = screen != nullptr ? juce::roundToInt (screen->userBounds.getWidth()) - 40 : wideWindowWidth;
        window->setSize (juce::jmin (wideWindowWidth, maxWidth), window->getHeight());
    }

    updateDiagram();
    resized();
}

void FaustCodeView::updateDiagram()
{
    if (! diagram.isVisible())
        return;

    if (shown == Shown::library)
        diagram.showMessage (TRANS ("voice.lib is a library without \"process\" - there is no diagram for it."));
    else if (! LiveEngine::isAvailable())
        diagram.showMessage (TRANS ("The diagram needs libfaust (like the live model):") + "\n" + LiveEngine::getUnavailableReason());
    else if (isLive())
        diagram.setCode (live.getRunningCode().isNotEmpty() ? live.getRunningCode() : live.getDraft());   // nur Code, der sich uebersetzen liess
    else
        diagram.setCode (PhysModSynthProcessor::getModelSource (juce::String (getResonatorTypes()[(size_t) modelIndex].id)));
}

FaustCodeView::~FaustCodeView()
{
    // Ein noch nicht uebersetzter Entwurf soll nicht verloren gehen
    if (isTimerRunning())
        timerCallback();

    live.removeChangeListener (this);
    document.removeListener (this);
}

bool FaustCodeView::isLive() const
{
    return modelIndex == (int) getResonatorTypes().size();
}

//==============================================================================
void FaustCodeView::setEditorText (const juce::String& newText)
{
    if (document.getAllContent() == newText)
        return;

    const juce::ScopedValueSetter<bool> guard (settingText, true);
    document.replaceAllContent (newText);
    editor.moveCaretToTop (false);
    editor.scrollToLine (0);
}

void FaustCodeView::showModel (int newModelIndex)
{
    const auto& types = getResonatorTypes();
    modelIndex = juce::jlimit (0, (int) types.size(), newModelIndex);
    shown = Shown::model;

    if (isLive())
    {
        modelButton.setButtonText ("Live.dsp");
        live.ensureRunning();
        setEditorText (live.getDraft());
        editor.setReadOnly (! LiveEngine::isAvailable());
    }
    else
    {
        const auto id = juce::String (types[(size_t) modelIndex].id);
        modelButton.setButtonText (id + ".dsp");

        const auto source = PhysModSynthProcessor::getModelSource (id);
        setEditorText (source.isNotEmpty() ? source
                                           : "// " + id + ".dsp ist nicht einkompiliert.\n"
                                             "// (Modelle, die direkt in C++ geschrieben sind, haben keinen Faust-Code.)\n");
        editor.setReadOnly (true);
    }

    modelButton.setToggleState (true, juce::dontSendNotification);
    libraryButton.setToggleState (false, juce::dontSendNotification);
    updateLiveStatus();
    updateDiagram();
    resized();
}

void FaustCodeView::showLibrary()
{
    // Erst einen offenen Entwurf sichern, dann die Bibliothek (nur lesen) zeigen
    if (isTimerRunning())
        timerCallback();

    shown = Shown::library;
    setEditorText (loadLibrarySource());
    editor.setReadOnly (true);

    modelButton.setToggleState (false, juce::dontSendNotification);
    libraryButton.setToggleState (true, juce::dontSendNotification);
    updateLiveStatus();
    updateDiagram();
    resized();
}

void FaustCodeView::updateLiveStatus()
{
    const bool editing = isLive() && shown == Shown::model;

    editLiveButton.setVisible (! isLive() && shown == Shown::model && LiveEngine::isAvailable());
    templateButton.setVisible (editing);
    revertButton.setVisible (editing);
    saveButton.setVisible (editing);
    saveAsButton.setVisible (editing);
    output.setVisible (editing);

    revertButton.setEnabled (live.canRevert());
    revertButton.setButtonText (live.canRevert() ? TRANS ("Back") + " (" + juce::String (live.getNumVersions() - 1) + ")" : TRANS ("Back"));

    errorLine = 0;

    if (! editing)
    {
        hint.setText (shown == Shown::library ? TRANS ("read only")
                                              : TRANS ("built-in model - read only"),
                      juce::dontSendNotification);
        hint.setColour (juce::Label::textColourId, dimText);
        errorLineButton.setVisible (false);
        return;
    }

    if (! LiveEngine::isAvailable())
    {
        hint.setText (TRANS ("Live model not available"), juce::dontSendNotification);
        hint.setColour (juce::Label::textColourId, bad);
        output.setColour (juce::TextEditor::textColourId, bad);
        output.setText (LiveEngine::getUnavailableReason(), false);
        errorLineButton.setVisible (false);
        return;
    }

    const bool ok = live.lastCompileSucceeded();
    const bool waiting = isTimerRunning();

    hint.setText (waiting ? TRANS ("compiling shortly ...")
                          : (ok ? TRANS ("running - this code is sounding")
                                : TRANS ("Error - the last working version is sounding")),
                  juce::dontSendNotification);
    hint.setColour (juce::Label::textColourId, waiting ? dimText : (ok ? good : bad));

    output.setColour (juce::TextEditor::textColourId, ok ? good : bad);
    output.setText (live.getMessages(), false);

    if (! ok)
        errorLine = findErrorLine (live.getMessages());

    errorLineButton.setVisible (errorLine > 0);
    errorLineButton.setButtonText (TRANS ("Line") + " " + juce::String (errorLine));
}

//==============================================================================
void FaustCodeView::documentEdited()
{
    if (settingText || ! isLive() || shown != Shown::model)
        return;

    // Der Entwurf wird sofort gemerkt (er ueberlebt das Schliessen des Fensters),
    // uebersetzt wird erst nach einer kurzen Tipp-Pause.
    live.setDraft (document.getAllContent());
    startTimer (compileDelayMs);
    updateLiveStatus();
    resized();
}

void FaustCodeView::timerCallback()
{
    stopTimer();

    if (isLive() && LiveEngine::isAvailable())
        live.compile (live.getDraft());       // loest changeListenerCallback aus
}

void FaustCodeView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    // Uebersetzt (mit oder ohne Erfolg) oder auf eine fruehere Version zurueckgesetzt.
    // Den Editor nur anfassen, wenn sich der Entwurf von aussen geaendert hat ("Zurueck").
    if (isLive() && shown == Shown::model && ! isTimerRunning())
        setEditorText (live.getDraft());

    updateLiveStatus();
    updateDiagram();
    resized();
}

//==============================================================================
void FaustCodeView::editInLiveModel()
{
    const auto code = document.getAllContent();

    // Die aktuellen Reglerstellungen des festen Modells mitnehmen: das Live-Modell
    // klingt dann zunaechst genau gleich.
    if (juce::isPositiveAndBelow (modelIndex, (int) getResonatorTypes().size()))
    {
        const auto& type = getResonatorTypes()[(size_t) modelIndex];
        juce::StringArray values;

        for (const auto& p : type.params)
            if (auto* value = processor.getParameters().getRawParameterValue (getModelParamId (type, p)))
                values.add (juce::String (p.id) + "=" + juce::String (value->load(), 6));

        live.setValuesFromString (values.joinIntoString (";"));
    }

    live.compile (code);

    // Live-Modell auswaehlen (letzter Eintrag der Resonator-Auswahl)
    if (auto* model = processor.getParameters().getParameter (ids::model))
        model->setValueNotifyingHost (model->convertTo0to1 ((float) getResonatorTypes().size()));
}

void FaustCodeView::showTemplateMenu()
{
    juce::PopupMenu menu;
    const auto& types = getResonatorTypes();

    for (size_t i = 0; i < types.size(); ++i)
        menu.addItem ((int) i + 1, TRANS (juce::String (types[i].name)) + "  (" + juce::String (types[i].id) + ".dsp)");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (templateButton),
                        [safeThis = juce::Component::SafePointer<FaustCodeView> (this)] (int result)
                        {
                            if (safeThis == nullptr || result <= 0)
                                return;

                            const auto& all = getResonatorTypes();
                            const auto source = PhysModSynthProcessor::getModelSource (juce::String (all[(size_t) result - 1].id));

                            // Die bisherige Version bleibt ueber "Zurueck" erreichbar
                            if (source.isNotEmpty())
                            {
                                safeThis->stopTimer();
                                safeThis->live.useDefaultValuesOnNextCompile();
                                safeThis->live.compile (source);
                            }
                        });
}

void FaustCodeView::revert()
{
    stopTimer();
    live.revertToPrevious();        // setzt Entwurf und Editor ueber changeListenerCallback
}

void FaustCodeView::jumpToErrorLine()
{
    if (errorLine <= 0)
        return;

    const juce::CodeDocument::Position start (document, errorLine - 1, 0);
    const juce::CodeDocument::Position end (document, errorLine - 1, 100000);
    editor.grabKeyboardFocus();
    editor.selectRegion (start, end);
    editor.scrollToKeepCaretOnScreen();
}

void FaustCodeView::save()
{
    // Stammt der Code aus einer Datei, dorthin schreiben - sonst nach dem Namen fragen
    if (live.getCurrentFile() == juce::File())
    {
        saveAs();
        return;
    }

    if (isTimerRunning())
        timerCallback();

    const bool written = live.saveToCurrentFile();
    output.setColour (juce::TextEditor::textColourId, written ? good : bad);
    output.setText ((written ? TRANS ("Saved: ") : TRANS ("Could not save: ")) + live.getCurrentFile().getFullPathName(), false);
}

void FaustCodeView::saveAs()
{
    // Vorschlag: der Ordner fuer eigene Instrumente - dort erscheint die Datei sofort in der Auswahl
    const auto folder = LiveEngine::getUserInstrumentFolder();
    folder.createDirectory();

    const auto current = live.getCurrentFile();
    const auto suggestion = current != juce::File() ? current : folder.getChildFile (TRANS ("My instrument") + ".dsp");

    fileChooser = std::make_unique<juce::FileChooser> (TRANS ("Save Faust instrument"), suggestion, "*.dsp");

    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safeThis = juce::Component::SafePointer<FaustCodeView> (this)] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();

                                  if (safeThis == nullptr || file == juce::File())
                                      return;

                                  const auto target = file.withFileExtension ("dsp");
                                  const bool written = target.replaceWithText (safeThis->document.getAllContent(), false, false, nullptr);
                                  const bool inUserFolder = target.getParentDirectory() == LiveEngine::getUserInstrumentFolder();

                                  if (written)
                                      safeThis->live.setCurrentFile (target);

                                  safeThis->output.setColour (juce::TextEditor::textColourId, written ? good : bad);
                                  safeThis->output.setText (! written ? TRANS ("The file could not be written: ") + target.getFullPathName()
                                                                      : TRANS ("Saved: ") + target.getFullPathName() + "\n\n"
                                                                        + (inUserFolder ? TRANS ("The instrument is now in the selection of your own instruments (resonator \"Live (Faust)\").") + "\n"
                                                                                        : TRANS ("Note: only files in the folder for your own instruments appear in the selection:") + "\n"
                                                                                              + LiveEngine::getUserInstrumentFolder().getFullPathName() + "\n")
                                                                        + TRANS ("It becomes a built-in, automatable model when the file is in dsp/ of the project\nand its name is appended at the END of pms_add_resonators(...) in CMakeLists.txt (twice); then rebuild."),
                                                            false);
                              });
}

bool FaustCodeView::keyPressed (const juce::KeyPress& key)
{
    // Strg+S speichert (nur beim Live-Modell)
    if (key == juce::KeyPress ('s', juce::ModifierKeys::commandModifier, 0) && isLive() && shown == Shown::model)
    {
        save();
        return true;
    }

    return false;
}

//==============================================================================
void FaustCodeView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xFF191C22));
}

void FaustCodeView::resized()
{
    auto area = getLocalBounds().reduced (6);
    auto bar = area.removeFromTop (30);

    modelButton.setBounds (bar.removeFromLeft (110));
    bar.removeFromLeft (4);
    libraryButton.setBounds (bar.removeFromLeft (90));
    bar.removeFromLeft (12);

    if (editLiveButton.isVisible())
    {
        editLiveButton.setBounds (bar.removeFromLeft (200));
        bar.removeFromLeft (4);
    }

    for (auto* b : { &templateButton, &revertButton, &saveButton, &saveAsButton })
    {
        if (b->isVisible())
        {
            b->setBounds (bar.removeFromLeft (b == &saveAsButton ? 120 : (b == &saveButton ? 84 : 96)));
            bar.removeFromLeft (4);
        }
    }

    copyButton.setBounds (bar.removeFromRight (76));
    bar.removeFromRight (4);
    diagramButton.setBounds (bar.removeFromRight (84));
    bar.removeFromRight (8);

    if (errorLineButton.isVisible())
    {
        errorLineButton.setBounds (bar.removeFromRight (84));
        bar.removeFromRight (6);
    }

    hint.setBounds (bar);

    if (output.isVisible())
    {
        output.setBounds (area.removeFromBottom (juce::jmin (130, area.getHeight() / 3)));
        area.removeFromBottom (6);
    }

    area.removeFromTop (6);

    if (diagram.isVisible())
    {
        juce::Component* parts[] = { &editor, &splitBar, &diagram };
        splitLayout.layOutComponents (parts, 3, area.getX(), area.getY(), area.getWidth(), area.getHeight(), false, true);
    }
    else
    {
        editor.setBounds (area);
    }
}

//==============================================================================
class FaustCodeButtonItem::Window final : public juce::DocumentWindow
{
public:
    Window (PhysModSynthProcessor& processor, std::function<void()> closeCallback)
        : juce::DocumentWindow ("PhysModSynth - Faust Code", juce::Colour (0xFF191C22), juce::DocumentWindow::closeButton),
          onClose (std::move (closeCallback))
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new FaustCodeView (processor), false);
        setResizable (true, true);
        setResizeLimits (640, 360, 2400, 2000);
        centreWithSize (FaustCodeView::isDiagramShownByDefault() ? wideWindowWidth : 920, 800);
        setVisible (true);
    }

    void closeButtonPressed() override
    {
        // Loescht dieses Fenster - danach nichts mehr anfassen
        if (auto callback = onClose)
            callback();
    }

private:
    std::function<void()> onClose;
};

FaustCodeButtonItem::FaustCodeButtonItem (foleys::MagicGUIBuilder& builder, const juce::ValueTree& node) : foleys::GuiItem (builder, node)
{
    setColourTranslation ({ { "button-color", juce::TextButton::buttonColourId },
                            { "button-on-color", juce::TextButton::buttonOnColourId },
                            { "button-off-text", juce::TextButton::textColourOffId },
                            { "button-on-text", juce::TextButton::textColourOnId } });

    processor = dynamic_cast<PhysModSynthProcessor*> (builder.getMagicState().getProcessor());

    button.setTooltip (TRANS ("Show the Faust source of the selected resonator; the live model can be edited there"));
    button.setClickingTogglesState (false);
    button.onClick = [this] { toggleWindow(); };
    addAndMakeVisible (button);
}

FaustCodeButtonItem::~FaustCodeButtonItem() = default;

void FaustCodeButtonItem::toggleWindow()
{
    if (processor == nullptr)
        return;

    if (window != nullptr)
    {
        window.reset();
    }
    else
    {
        // Das Schliessen wird verzoegert ausgefuehrt, damit sich das Fenster nicht
        // mitten in seinem eigenen Callback loescht.
        juce::Component::SafePointer<juce::Component> safeThis (this);

        window = std::make_unique<Window> (*processor, [this, safeThis]
        {
            juce::MessageManager::callAsync ([this, safeThis]
            {
                if (safeThis != nullptr)
                {
                    window.reset();
                    button.setToggleState (false, juce::dontSendNotification);
                }
            });
        });
    }

    button.setToggleState (window != nullptr, juce::dontSendNotification);
}

} // namespace pms
