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

    /** Liest eine einkompilierte Datei, z.B. "Flute.dsp" (Ressourcenname "Flute_dsp"). */
    juce::String loadEmbeddedFile (const juce::String& fileName)
    {
        int size = 0;

        if (const auto* data = BinaryData::getNamedResource (fileName.replaceCharacter ('.', '_').toRawUTF8(), size))
            return juce::String::fromUTF8 (data, size);

        return "// " + fileName + " ist nicht einkompiliert.\n"
               "// (Modelle, die direkt in C++ geschrieben sind, haben keinen Faust-Code.)\n";
    }
}

//==============================================================================
FaustCodeView::FaustCodeView (juce::AudioProcessorValueTreeState& state)
    : modelAttachment (*state.getParameter (ids::model), [this] (float value) { showModel (juce::roundToInt (value)); })
{
    editor.setReadOnly (true);
    editor.setLineNumbersShown (true);
    editor.setScrollbarThickness (10);
    editor.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 14.0f, juce::Font::plain));

    editor.setColour (juce::CodeEditorComponent::backgroundColourId, background);
    editor.setColour (juce::CodeEditorComponent::defaultTextColourId, text);
    editor.setColour (juce::CodeEditorComponent::lineNumberBackgroundId, panel);
    editor.setColour (juce::CodeEditorComponent::lineNumberTextId, dimText);
    editor.setColour (juce::CodeEditorComponent::highlightColourId, accent.withAlpha (0.35f));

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

    for (auto* b : { &modelButton, &libraryButton, &copyButton })
    {
        b->setColour (juce::TextButton::buttonColourId, panel);
        b->setColour (juce::TextButton::buttonOnColourId, accent);
        b->setColour (juce::TextButton::textColourOffId, text);
        b->setColour (juce::TextButton::textColourOnId, background);
        addAndMakeVisible (b);
    }

    modelButton.setTooltip ("Faust-Code des gewaehlten Resonators");
    libraryButton.setTooltip ("Gemeinsame Stimmen-Schnittstelle aller Modelle (freq, gain, gate, pressure, timbre)");
    copyButton.setTooltip ("Ganzen Text in die Zwischenablage kopieren, z.B. fuer die Faust-IDE (faustide.grame.fr)");

    modelButton.onClick = [this] { showFile (modelFile); };
    libraryButton.onClick = [this] { showFile ("voice.lib"); };
    copyButton.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (document.getAllContent()); };

    hint.setText ("nur Anzeige - geaendert wird der Code in dsp/ und beim Bauen uebersetzt", juce::dontSendNotification);
    hint.setColour (juce::Label::textColourId, dimText);
    hint.setFont (juce::FontOptions (13.0f));
    hint.setJustificationType (juce::Justification::centredRight);
    hint.setMinimumHorizontalScale (0.7f);

    addAndMakeVisible (hint);
    addAndMakeVisible (editor);

    modelAttachment.sendInitialUpdate();
}

void FaustCodeView::showModel (int modelIndex)
{
    const auto& types = getResonatorTypes();

    if (! juce::isPositiveAndBelow (modelIndex, (int) types.size()))
        return;

    modelFile = juce::String (types[(size_t) modelIndex].id) + ".dsp";
    modelButton.setButtonText (modelFile);
    showFile (modelFile);
}

void FaustCodeView::showFile (const juce::String& fileName)
{
    document.replaceAllContent (loadEmbeddedFile (fileName));
    editor.moveCaretToTop (false);
    editor.scrollToLine (0);

    modelButton.setToggleState (fileName == modelFile, juce::dontSendNotification);
    libraryButton.setToggleState (fileName != modelFile, juce::dontSendNotification);
}

void FaustCodeView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xFF191C22));
}

void FaustCodeView::resized()
{
    auto area = getLocalBounds().reduced (6);
    auto bar = area.removeFromTop (30);

    modelButton.setBounds (bar.removeFromLeft (130));
    bar.removeFromLeft (4);
    libraryButton.setBounds (bar.removeFromLeft (100));
    copyButton.setBounds (bar.removeFromRight (70));
    bar.removeFromRight (8);
    hint.setBounds (bar);

    area.removeFromTop (6);
    editor.setBounds (area);
}

//==============================================================================
class FaustCodeButtonItem::Window final : public juce::DocumentWindow
{
public:
    Window (juce::AudioProcessorValueTreeState& state, std::function<void()> closeCallback)
        : juce::DocumentWindow ("PhysModSynth - Faust Code", juce::Colour (0xFF191C22), juce::DocumentWindow::closeButton),
          onClose (std::move (closeCallback))
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new FaustCodeView (state), false);
        setResizable (true, true);
        setResizeLimits (480, 300, 2400, 2000);
        centreWithSize (860, 720);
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

    if (auto* processor = dynamic_cast<PhysModSynthProcessor*> (builder.getMagicState().getProcessor()))
        state = &processor->getParameters();

    button.setTooltip ("Faust-Quelltext des gewaehlten Resonators anzeigen");
    button.setClickingTogglesState (false);
    button.onClick = [this] { toggleWindow(); };
    addAndMakeVisible (button);
}

FaustCodeButtonItem::~FaustCodeButtonItem() = default;

void FaustCodeButtonItem::toggleWindow()
{
    if (state == nullptr)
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

        window = std::make_unique<Window> (*state, [this, safeThis]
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
