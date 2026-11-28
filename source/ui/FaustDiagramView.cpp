#include "FaustDiagramView.h"

#include "live/LiveFaust.h"

#include <mutex>

namespace pms
{

namespace
{
    const juce::Colour background { 0xFF14171C };
    const juce::Colour panel      { 0xFF22262E };
    const juce::Colour accent     { 0xFFE0A030 };
    const juce::Colour text       { 0xFFD8DCE2 };
    const juce::Colour dimText    { 0xFF8E96A3 };
    const juce::Colour bad        { 0xFFE8736B };

    const int toolbarHeight = 30;
    const float maxFitScale = 3.0f;     // kleine Diagramme nicht riesig aufblasen

    juce::File getCacheRoot()
    {
        return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PhysModSynth-Diagramme");
    }

    /** Alte Diagramm-Ordner wegraeumen (einmal pro Programmlauf). */
    void cleanUpCache()
    {
        static std::once_flag once;

        std::call_once (once, []
        {
            const auto limit = juce::Time::getCurrentTime() - juce::RelativeTime::days (2);

            for (const auto& folder : getCacheRoot().findChildFiles (juce::File::findDirectories, false))
                if (folder.getLastModificationTime() < limit)
                    folder.deleteRecursively();
        });
    }
}

//==============================================================================
/** Erzeugt die SVG-Dateien im Hintergrund und meldet das Ergebnis im Message-Thread. */
class FaustDiagramView::Job final : public juce::ThreadPoolJob
{
public:
    Job (FaustDiagramView& view, int jobNumber, juce::String codeToDraw)
        : juce::ThreadPoolJob ("Faust-Diagramm"), owner (&view), number (jobNumber), source (std::move (codeToDraw))
    {
    }

    JobStatus runJob() override
    {
        cleanUpCache();

        // Pro Code ein Ordner: dasselbe Programm wird nur einmal gezeichnet
        const auto folder = getCacheRoot().getChildFile (juce::String::toHexString (source.hashCode64())
                                                         + "-" + juce::String (source.length()));
        juce::File top;
        juce::String error;

        for (const auto& file : folder.findChildFiles (juce::File::findFiles, true, "process.svg"))
            top = file;

        if (top == juce::File())
        {
            folder.deleteRecursively();     // Reste eines abgebrochenen Versuchs
            top = LiveEngine::createDiagrams (source, folder, error);
        }
        else
        {
            folder.setLastModificationTime (juce::Time::getCurrentTime());
        }

        juce::MessageManager::callAsync ([weak = owner, n = number, top, error]
        {
            if (auto* view = weak.get())
                view->diagramsReady (n, top, error);
        });

        return jobHasFinished;
    }

private:
    juce::WeakReference<FaustDiagramView> owner;
    const int number;
    const juce::String source;
};

//==============================================================================
FaustDiagramView::FaustDiagramView()
{
    for (auto* b : { &backButton, &topButton })
    {
        b->setColour (juce::TextButton::buttonColourId, panel);
        b->setColour (juce::TextButton::textColourOffId, text);
        addAndMakeVisible (b);
    }

    backButton.setTooltip (TRANS ("One level back"));
    topButton.setTooltip (TRANS ("To the top level (process)"));
    backButton.onClick = [this] { goBack(); };
    topButton.onClick = [this] { goTop(); };

    title.setColour (juce::Label::textColourId, text);
    title.setFont (juce::FontOptions (13.0f));
    title.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (title);

    updateButtons();
}

FaustDiagramView::~FaustDiagramView()
{
    // libfaust laesst sich nicht unterbrechen - auf einen laufenden Auftrag warten
    pool.removeAllJobs (true, 20000);
}

//==============================================================================
void FaustDiagramView::setCode (const juce::String& newCode)
{
    if (newCode == code && message.isEmpty() && (drawable != nullptr || busy))
        return;

    code = newCode;
    message.clear();

    if (code.trim().isEmpty())
    {
        busy = false;
        drawable.reset();
        links.clear();
        hovered = nullptr;
        page = juce::File();
        backStack.clear();
        updateButtons();
        repaint();
        return;
    }

    busy = true;
    pool.addJob (new Job (*this, ++jobCounter, code), true);
    updateButtons();
    repaint();
}

void FaustDiagramView::showMessage (const juce::String& newMessage)
{
    ++jobCounter;               // ein laufender Auftrag wird ignoriert
    busy = false;
    code.clear();
    message = newMessage;
    drawable.reset();
    links.clear();
    hovered = nullptr;
    page = juce::File();
    backStack.clear();
    updateButtons();
    repaint();
}

void FaustDiagramView::diagramsReady (int job, const juce::File& topPage, const juce::String& error)
{
    if (job != jobCounter)
        return;                 // inzwischen ist anderer Code dran

    busy = false;

    if (topPage == juce::File())
    {
        // Kein Diagramm (Code fehlerhaft): das alte bleibt stehen, darueber die Meldung
        message = error;
        updateButtons();
        repaint();
        return;
    }

    message.clear();

    // Nach dem Neu-Uebersetzen moeglichst auf derselben Ebene bleiben
    const auto previousBlock = page != juce::File() ? blockNameOf (page) : juce::String();
    backStack.clear();

    if (previousBlock.isNotEmpty() && previousBlock != "process")
    {
        const auto candidates = topPage.getParentDirectory().findChildFiles (juce::File::findFiles, false, previousBlock + "-*.svg");

        if (candidates.size() == 1 && showPage (candidates.getFirst()))
        {
            backStack.push_back (topPage);
            updateButtons();
            return;
        }
    }

    showPage (topPage);
    fitToView();
    updateButtons();
}

//==============================================================================
juce::String FaustDiagramView::blockNameOf (const juce::File& svgFile)
{
    // "string-0000010D86A82DE0.svg" -> "string"
    const auto name = svgFile.getFileNameWithoutExtension();
    return name.containsChar ('-') ? name.upToLastOccurrenceOf ("-", false, false) : name;
}

bool FaustDiagramView::showPage (const juce::File& svgFile)
{
    auto xml = juce::XmlDocument::parse (svgFile);

    if (xml == nullptr || ! xml->hasTagName ("svg"))
        return false;

    // Faust gibt die Groesse in mm an; mit width/height = viewBox stimmen die Koordinaten
    // der Zeichnung mit denen der Links ueberein.
    const auto viewBox = juce::StringArray::fromTokens (xml->getStringAttribute ("viewBox"), " ,", "");

    if (viewBox.size() != 4)
        return false;

    pageBounds = { viewBox[0].getFloatValue(), viewBox[1].getFloatValue(), viewBox[2].getFloatValue(), viewBox[3].getFloatValue() };
    xml->setAttribute ("width", viewBox[2]);
    xml->setAttribute ("height", viewBox[3]);

    // Anklickbare Bloecke: <a xlink:href="datei.svg"> mit Rechtecken darin
    std::vector<Link> newLinks;
    std::function<void (const juce::XmlElement&)> collect = [&] (const juce::XmlElement& element)
    {
        for (auto* child : element.getChildIterator())
        {
            if (child->hasTagName ("a"))
            {
                const auto target = child->getStringAttribute ("xlink:href");
                juce::Rectangle<float> area;

                for (auto* shape : child->getChildWithTagNameIterator ("rect"))
                {
                    const juce::Rectangle<float> r ((float) shape->getDoubleAttribute ("x"), (float) shape->getDoubleAttribute ("y"),
                                                    (float) shape->getDoubleAttribute ("width"), (float) shape->getDoubleAttribute ("height"));
                    area = area.isEmpty() ? r : area.getUnion (r);
                }

                if (target.endsWithIgnoreCase (".svg") && ! area.isEmpty())
                    newLinks.push_back ({ area, target });
            }
            else
            {
                collect (*child);
            }
        }
    };
    collect (*xml);

    auto newDrawable = juce::Drawable::createFromSVGString (xml->toString());

    if (newDrawable == nullptr)
        return false;

    drawable = std::move (newDrawable);
    links = std::move (newLinks);
    hovered = nullptr;
    page = svgFile;
    title.setText (blockNameOf (svgFile), juce::dontSendNotification);
    repaint();
    return true;
}

void FaustDiagramView::openLink (const juce::String& target)
{
    const auto file = page.getParentDirectory().getChildFile (target);
    const auto previous = page;

    if (file.existsAsFile() && showPage (file))
    {
        backStack.push_back (previous);
        fitToView();
        updateButtons();
    }
}

void FaustDiagramView::goBack()
{
    if (backStack.empty())
        return;

    const auto previous = backStack.back();
    backStack.pop_back();
    showPage (previous);
    fitToView();
    updateButtons();
}

void FaustDiagramView::goTop()
{
    if (backStack.empty())
        return;

    const auto top = backStack.front();
    backStack.clear();
    showPage (top);
    fitToView();
    updateButtons();
}

void FaustDiagramView::updateButtons()
{
    backButton.setEnabled (! backStack.empty());
    topButton.setEnabled (! backStack.empty());

    if (drawable == nullptr)
        title.setText (busy ? TRANS ("Creating diagram ...") : juce::String(), juce::dontSendNotification);
}

//==============================================================================
void FaustDiagramView::fitToView()
{
    zoom = 1.0f;
    pan = {};
    repaint();
}

juce::AffineTransform FaustDiagramView::getTransform() const
{
    // Einpassen (zentriert), dann Zoom und Verschiebung des Benutzers
    const auto area = getLocalBounds().withTrimmedTop (toolbarHeight).reduced (8).toFloat();

    if (pageBounds.isEmpty() || area.isEmpty())
        return {};

    const auto scale = juce::jmin (area.getWidth() / pageBounds.getWidth(), area.getHeight() / pageBounds.getHeight(), maxFitScale);
    const auto base = juce::AffineTransform::translation (-pageBounds.getCentreX(), -pageBounds.getCentreY())
                          .scaled (scale)
                          .translated (area.getCentreX(), area.getCentreY());

    return base.followedBy (juce::AffineTransform::scale (zoom).translated (pan));
}

const FaustDiagramView::Link* FaustDiagramView::findLink (juce::Point<float> position) const
{
    if (drawable == nullptr || position.y < (float) toolbarHeight)
        return nullptr;

    const auto inSvg = position.transformedBy (getTransform().inverted());

    for (const auto& link : links)
        if (link.area.contains (inSvg))
            return &link;

    return nullptr;
}

//==============================================================================
void FaustDiagramView::paint (juce::Graphics& g)
{
    g.fillAll (background);
    g.setColour (panel);
    g.fillRect (getLocalBounds().removeFromTop (toolbarHeight));

    const auto content = getLocalBounds().withTrimmedTop (toolbarHeight);

    if (drawable != nullptr)
    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (content);

        const auto transform = getTransform();
        drawable->draw (g, 1.0f, transform);

        if (hovered != nullptr)
        {
            juce::Path outline;
            outline.addRoundedRectangle (hovered->area.expanded (1.5f), 1.0f);
            g.setColour (accent);
            g.strokePath (outline, juce::PathStrokeType (2.0f), transform);
        }
    }

    // Hinweise und Meldungen
    auto textArea = content.reduced (12);
    g.setFont (juce::FontOptions (13.0f));

    if (message.isNotEmpty())
    {
        auto box = textArea.removeFromBottom (juce::jmin (160, textArea.getHeight() / 2));
        g.setColour (background.withAlpha (0.9f));
        g.fillRect (box);
        g.setColour (bad);
        g.drawFittedText ((drawable != nullptr ? TRANS ("No new diagram (the last one stays):") + "\n" : juce::String()) + message,
                          box.reduced (6), juce::Justification::topLeft, 10);
    }
    else if (drawable == nullptr)
    {
        g.setColour (dimText);
        g.drawFittedText (busy ? TRANS ("Creating diagram ...") : TRANS ("No diagram"), textArea, juce::Justification::centred, 3);
    }
    else if (! links.empty())
    {
        g.setColour (dimText);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (TRANS ("Click a dark blue block = open  |  mouse wheel = zoom  |  double-click = fit"),
                    textArea.removeFromBottom (16), juce::Justification::centredLeft);
    }
}

void FaustDiagramView::resized()
{
    auto bar = getLocalBounds().removeFromTop (toolbarHeight).reduced (4, 3);
    backButton.setBounds (bar.removeFromLeft (76));
    bar.removeFromLeft (4);
    topButton.setBounds (bar.removeFromLeft (76));
    bar.removeFromLeft (10);
    title.setBounds (bar);
}

//==============================================================================
void FaustDiagramView::mouseMove (const juce::MouseEvent& event)
{
    const auto* link = findLink (event.position);

    if (link != hovered)
    {
        hovered = link;
        setMouseCursor (link != nullptr ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void FaustDiagramView::mouseDown (const juce::MouseEvent&)
{
    panAtMouseDown = pan;
    dragged = false;
}

void FaustDiagramView::mouseDrag (const juce::MouseEvent& event)
{
    if (event.getDistanceFromDragStart() > 3)
        dragged = true;

    if (dragged)
    {
        pan = panAtMouseDown + event.getOffsetFromDragStart().toFloat();
        repaint();
    }
}

void FaustDiagramView::mouseUp (const juce::MouseEvent& event)
{
    if (dragged || event.mods.isPopupMenu())
        return;

    if (const auto* link = findLink (event.position))
        openLink (link->target);       // ersetzt links - danach `link` nicht mehr benutzen
}

void FaustDiagramView::mouseDoubleClick (const juce::MouseEvent&)
{
    fitToView();
}

void FaustDiagramView::mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    // Um den Mauszeiger herum zoomen: der Punkt unter der Maus bleibt stehen
    const auto newZoom = juce::jlimit (0.2f, 30.0f, zoom * std::exp (wheel.deltaY * 1.5f));
    const auto p = event.position;
    const auto beforeZoom = (p - pan) / zoom;

    pan = p - beforeZoom * newZoom;
    zoom = newZoom;
    repaint();
}

} // namespace pms
