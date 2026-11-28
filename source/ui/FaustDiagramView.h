#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace pms
{

/** Blockdiagramm eines Faust-Programms - wie "faust -svg" bzw. die Diagramm-Ansicht der Faust-IDE.

    Die SVG-Dateien erzeugt libfaust in einem Hintergrund-Thread (LiveEngine::createDiagrams) in
    einen Ordner unter %TEMP%\PhysModSynth-Diagramme (pro Code ein Ordner, wird wiederverwendet).
    Faust zerlegt grosse Programme in Ebenen: ein dunkelblauer Block steht fuer eine Funktion und
    oeffnet per Klick deren eigenes Diagramm. "Zurueck" geht eine Ebene zurueck.

    Bedienung: Klick auf Block = oeffnen, Mausrad = zoomen, Ziehen = verschieben,
    Doppelklick = einpassen. */
class FaustDiagramView final : public juce::Component
{
public:
    FaustDiagramView();
    ~FaustDiagramView() override;

    /** Zeigt das Diagramm zu diesem Code (leer = keins). Bleibt der Code gleich, passiert nichts. */
    void setCode (const juce::String& code);

    /** Statt eines Diagramms einen Hinweis zeigen (z.B. "voice.lib hat kein process"). */
    void showMessage (const juce::String& message);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    /** Fuer Tests: die gerade gezeigte SVG-Datei und die Zahl der anklickbaren Bloecke. */
    juce::File getCurrentPage() const           { return page; }
    int getNumLinks() const                     { return (int) links.size(); }
    bool isBusy() const                         { return busy; }

private:
    struct Link
    {
        juce::Rectangle<float> area;            // in SVG-Koordinaten (viewBox)
        juce::String target;                    // Dateiname im selben Ordner
    };

    void diagramsReady (int job, const juce::File& topPage, const juce::String& error);
    bool showPage (const juce::File& svgFile);
    void openLink (const juce::String& target);
    void goBack();
    void goTop();
    void fitToView();
    void updateButtons();
    juce::AffineTransform getTransform() const;
    const Link* findLink (juce::Point<float> position) const;
    static juce::String blockNameOf (const juce::File& svgFile);

    class Job;

    juce::String code, message;
    int jobCounter = 0;
    bool busy = false;

    juce::File page;
    std::vector<juce::File> backStack;
    std::unique_ptr<juce::Drawable> drawable;
    juce::Rectangle<float> pageBounds;
    std::vector<Link> links;

    float zoom = 1.0f;
    juce::Point<float> pan;
    juce::Point<float> panAtMouseDown;
    bool dragged = false;
    const Link* hovered = nullptr;

    juce::TextButton backButton { TRANS ("Back") }, topButton { "process" };
    juce::Label title;
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withNumberOfThreads (1).withThreadName ("Faust-Diagramm") };

    JUCE_DECLARE_WEAK_REFERENCEABLE (FaustDiagramView)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FaustDiagramView)
};

} // namespace pms
