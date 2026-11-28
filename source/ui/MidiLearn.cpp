#include "MidiLearn.h"

#include "PluginProcessor.h"
#include "ResonatorPanel.h"

namespace pms
{

namespace
{
    // Namen wie in foleys_MidiParameterMapper.cpp (dort nicht oeffentlich)
    const juce::Identifier mappingsId { "mappings" }, mappingId { "mapping" }, ccId { "cc" }, parameterId { "parameter" };

    const juce::Colour panel   { 0xFF2E333D };
    const juce::Colour accent  { 0xFFE0A030 };
    const juce::Colour text    { 0xFFD8DCE2 };
    const juce::Colour dimText { 0xFF8E96A3 };

    // Im MPE-Betrieb ist CC 74 die Vor/Zurueck-Bewegung der Taste (Timbre) - nicht zuweisbar
    const int timbreController = 74;

    // CC 120-127 sind Kanal-Befehle (z.B. "All Notes Off"), keine Regler
    bool isLearnable (int cc)   { return cc > 0 && cc < 120 && cc != timbreController; }
}

//==============================================================================
MidiMappings::MidiMappings (PhysModSynthProcessor& p) : processor (p), settings (p.getGuiSettings())
{
    settings.addListener (this);
    updateLiveMap();
}

MidiMappings::~MidiMappings()
{
    settings.removeListener (this);
}

juce::ValueTree MidiMappings::mappings() const
{
    return settings.getChildWithName (mappingsId);
}

int MidiMappings::getLastController() const
{
    return processor.getLastMidiController();
}

std::vector<MidiMappings::Entry> MidiMappings::getEntries() const
{
    std::vector<Entry> entries;

    for (const auto& child : mappings())
    {
        Entry e;
        e.cc = child.getProperty (ccId, 0);
        e.parameterId = child.getProperty (parameterId).toString();

        if (e.cc < 1 || e.parameterId.isEmpty())
            continue;

        if (e.parameterId.startsWith (livePrefix))
            e.name = juce::String (LiveEngine::modelName) + ": " + e.parameterId.fromFirstOccurrenceOf (livePrefix, false, false);
        else if (auto* parameter = processor.getParameters().getParameter (e.parameterId))
            e.name = (e.parameterId.contains ("_") ? e.parameterId.upToFirstOccurrenceOf ("_", false, false) + ": " : juce::String())
                   + parameter->getName (64);
        else
            e.name = e.parameterId;

        entries.push_back (std::move (e));
    }

    return entries;
}

void MidiMappings::remove (int cc, const juce::String& id)
{
    auto tree = mappings();

    for (int i = tree.getNumChildren(); --i >= 0;)
        if ((int) tree.getChild (i).getProperty (ccId, 0) == cc && tree.getChild (i).getProperty (parameterId).toString() == id)
            tree.removeChild (i, nullptr);
}

void MidiMappings::clear()
{
    mappings().removeAllChildren (nullptr);
}

juce::String MidiMappings::toString() const
{
    juce::StringArray parts;

    for (const auto& e : getEntries())
        parts.add (juce::String (e.cc) + "=" + e.parameterId);

    return parts.joinIntoString (";");
}

void MidiMappings::fromString (const juce::String& textToParse)
{
    clear();

    for (const auto& part : juce::StringArray::fromTokens (textToParse, ";", ""))
    {
        const auto cc = part.upToFirstOccurrenceOf ("=", false, false).getIntValue();
        const auto id = part.fromFirstOccurrenceOf ("=", false, false);

        if (cc > 0 && id.isNotEmpty())
            processor.mapMidiController (cc, id);
    }
}

void MidiMappings::valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree& child)
{
    // Pro Regler nur ein Controller: aeltere Zuordnungen desselben Reglers entfernen
    if (! changing && child.hasType (mappingId))
    {
        const juce::ScopedValueSetter<bool> guard (changing, true);
        const auto id = child.getProperty (parameterId).toString();

        for (int i = parent.getNumChildren(); --i >= 0;)
            if (parent.getChild (i) != child && parent.getChild (i).getProperty (parameterId).toString() == id)
                parent.removeChild (i, nullptr);
    }

    updateLiveMap();
}

void MidiMappings::updateLiveMap()
{
    // Regler des Live-Modells kennt foleys_gui_magic nicht - die bedient die LiveEngine selbst
    std::vector<std::pair<int, std::string>> liveMap;

    for (const auto& e : getEntries())
        if (e.parameterId.startsWith (livePrefix))
            liveMap.emplace_back (e.cc, e.parameterId.fromFirstOccurrenceOf (livePrefix, false, false).toStdString());

    processor.getLive().setControllerMap (std::move (liveMap));
}

//==============================================================================
MidiLearnOverlay::MidiLearnOverlay (MidiLearnBox& b, PhysModSynthProcessor& p) : box (b), processor (p)
{
    setInterceptsMouseClicks (false, false);
    startTimerHz (5);
}

MidiLearnOverlay::~MidiLearnOverlay()
{
    attachTo (nullptr);
}

void MidiLearnOverlay::attachTo (juce::Component* newEditor)
{
    if (editor != nullptr)
    {
        editor->removeComponentListener (this);
        editor->removeChildComponent (this);
    }

    editor = newEditor;

    if (editor != nullptr)
    {
        editor->addAndMakeVisible (this);
        editor->addComponentListener (this);
        setBounds (editor->getLocalBounds());
        toFront (false);
    }
}

void MidiLearnOverlay::componentMovedOrResized (juce::Component& component, bool, bool)
{
    setBounds (component.getLocalBounds());
}

std::vector<MidiLearnOverlay::Target> MidiLearnOverlay::findTargets (juce::Component& editor, PhysModSynthProcessor& processor)
{
    std::vector<Target> found;

    std::function<void (juce::Component&)> visit = [&] (juce::Component& c)
    {
        if (! c.isShowing())
            return;

        if (auto* panelItem = dynamic_cast<ResonatorPanelItem*> (&c))
        {
            // Die Knoepfe des Resonators wechseln mit dem Modell
            if (auto* resonatorPanel = panelItem->getPanel())
                for (const auto& knob : resonatorPanel->getKnobAreas())
                    found.push_back ({ knob.parameterId, knob.name, editor.getLocalArea (resonatorPanel, knob.bounds) });

            return;
        }

        if (auto* item = dynamic_cast<foleys::GuiItem*> (&c); item != nullptr && item->getNumChildComponents() <= 1)
        {
            // Einzelner Regler aus magic.xml (Slider, ComboBox ...)
            const auto id = item->getControlledParameterID (item->getLocalBounds().getCentre());

            if (auto* parameter = id.isNotEmpty() ? processor.getParameters().getParameter (id) : nullptr)
            {
                found.push_back ({ id, parameter->getName (64), editor.getLocalArea (item, item->getLocalBounds()) });
                return;
            }
        }

        for (auto* child : c.getChildren())
            visit (*child);
    };

    visit (editor);
    return found;
}

const MidiLearnOverlay::Target* MidiLearnOverlay::targetAt (juce::Point<int> position) const
{
    for (const auto& t : targets)
        if (t.bounds.contains (position))
            return &t;

    return nullptr;
}

void MidiLearnOverlay::timerCallback()
{
    if (editor == nullptr)
        return;

    const bool dragging = box.isDragging();

    if (dragging != wasDragging)
    {
        wasDragging = dragging;
        startTimerHz (dragging ? 30 : 5);
    }

    // Andere Teile des GUIs koennen spaeter hinzukommen - die Ebene bleibt oben
    if (editor->getChildren().getLast() != this)
        toFront (false);

    targets = findTargets (*editor, processor);

    std::map<juce::String, int> newControllers;
    for (const auto& e : processor.getMidiMappings().getEntries())
        newControllers[e.parameterId] = e.cc;

    // Neu zugeordnet? Dann diesen Knopf kurz aufleuchten lassen
    for (const auto& [id, cc] : newControllers)
        if (auto it = controllerOf.find (id); (it == controllerOf.end() || it->second != cc) && ! signature.isEmpty())
        {
            flashId = id;
            flashStart = juce::Time::getMillisecondCounter();
        }

    controllerOf = std::move (newControllers);

    juce::String newHovered;

    if (dragging)
        if (const auto* t = targetAt (getLocalPoint (nullptr, juce::Desktop::getMousePosition())))
            newHovered = t->parameterId;

    hoveredId = newHovered;

    juce::String newSignature ("x");
    for (const auto& t : targets)
        newSignature << t.parameterId << t.bounds.toString() << (controllerOf.count (t.parameterId) ? controllerOf[t.parameterId] : 0);

    const bool flashing = flashId.isNotEmpty() && juce::Time::getMillisecondCounter() - flashStart < 1200;

    if (! flashing && flashId.isNotEmpty())
    {
        flashId.clear();
        repaint();
    }

    if (newSignature != signature || dragging || flashing)
    {
        signature = newSignature;
        repaint();
    }

    if (flashing && getTimerInterval() > 40)
        startTimerHz (30);
    else if (! flashing && ! dragging && getTimerInterval() < 100)
        startTimerHz (5);
}

void MidiLearnOverlay::paint (juce::Graphics& g)
{
    const auto now = juce::Time::getMillisecondCounter();

    for (const auto& t : targets)
    {
        const auto area = t.bounds.toFloat().reduced (1.0f);

        // Gerade zugeordnet: kurz aufleuchten, dann ausblenden
        if (t.parameterId == flashId)
        {
            const auto alpha = 1.0f - juce::jlimit (0.0f, 1.0f, (float) (now - flashStart) / 1200.0f);
            g.setColour (accent.withAlpha (0.35f * alpha));
            g.fillRoundedRectangle (area, 6.0f);
            g.setColour (accent.withAlpha (alpha));
            g.drawRoundedRectangle (area, 6.0f, 2.0f);
        }

        // Schild mit der CC-Nummer rechts neben dem Drehknopf (bei schmalen Reglern nur die Zahl)
        if (auto it = controllerOf.find (t.parameterId); it != controllerOf.end())
        {
            const auto label = (area.getWidth() >= 90.0f ? "CC " : "") + juce::String (it->second);
            const juce::Font font (juce::FontOptions (10.0f, juce::Font::bold));
            const auto width = juce::GlyphArrangement::getStringWidthInt (font, label) + 8;
            const juce::Rectangle<float> tag (area.getRight() - (float) width, area.getCentreY() - 14.0f, (float) width, 13.0f);

            g.setColour (accent.withAlpha (0.9f));
            g.fillRoundedRectangle (tag, 3.0f);
            g.setColour (juce::Colour (0xFF1A1D23));
            g.setFont (font);
            g.drawText (label, tag, juce::Justification::centred);
        }
    }

    // Beim Ziehen: Ziel unter der Maus hervorheben
    if (box.isDragging())
    {
        const auto cc = box.getDraggedController();

        for (const auto& t : targets)
        {
            if (t.parameterId != hoveredId)
                continue;

            const auto area = t.bounds.toFloat().reduced (1.0f);
            g.setColour (accent.withAlpha (0.18f));
            g.fillRoundedRectangle (area, 6.0f);
            g.setColour (accent);
            g.drawRoundedRectangle (area, 6.0f, 2.0f);

            const auto caption = "CC " + juce::String (cc) + "  ->  " + t.name;
            const juce::Font font (juce::FontOptions (13.0f, juce::Font::bold));
            const auto width = (float) juce::GlyphArrangement::getStringWidthInt (font, caption) + 16.0f;
            auto bubble = juce::Rectangle<float> (width, 22.0f).withCentre ({ area.getCentreX(), area.getY() - 14.0f });
            bubble = bubble.constrainedWithin (getLocalBounds().toFloat());

            g.setColour (juce::Colour (0xF01A1D23));
            g.fillRoundedRectangle (bubble, 5.0f);
            g.setColour (accent);
            g.drawRoundedRectangle (bubble, 5.0f, 1.2f);
            g.setColour (text);
            g.setFont (font);
            g.drawText (caption, bubble, juce::Justification::centred);
        }
    }
}

//==============================================================================
MidiLearnBox::MidiLearnBox (PhysModSynthProcessor& p) : processor (p)
{
    overlay = std::make_unique<MidiLearnOverlay> (*this, p);
    updateTooltip();
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    startTimerHz (10);
}

MidiLearnBox::~MidiLearnBox()
{
    overlay.reset();
}

int MidiLearnBox::getDraggedController() const
{
    return processor.getLastMidiController();
}

void MidiLearnBox::parentHierarchyChanged()
{
    // Die Anzeige-Ebene liegt ueber dem ganzen Plugin-Fenster
    auto* editor = findParentComponentOfClass<juce::AudioProcessorEditor>();

    if (overlay != nullptr && overlay->getParentComponent() != editor)
        overlay->attachTo (editor);
}

void MidiLearnBox::timerCallback()
{
    const auto cc = processor.getMidiMappings().getLastController();
    const auto count = (int) processor.getMidiMappings().getEntries().size();
    const auto activity = processor.getLastMidiActivity();

    if (cc != shownController || count != shownCount || activity != shownActivity)
    {
        shownController = cc;
        shownCount = count;
        shownActivity = activity;
        updateTooltip();
        repaint();
    }
}

bool MidiLearnBox::isShowingOtherMessage() const
{
    // Zuletzt kam etwas anderes als ein CC (z.B. Pitchbend eines Mackie-Faders)
    return shownActivity != 0 && MidiActivity::kindOf (shownActivity) != MidiActivity::controller;
}

void MidiLearnBox::updateTooltip()
{
    juce::String tip ("MIDI Learn: einen Regler am Controller bewegen (dabei keine Taste spielen), dann dieses Feld "
                      "mit der Maus auf einen Drehknopf ziehen. Anklicken zeigt die Zuordnungen und entfernt sie.");

    if (shownActivity == 0)
        tip << "\n\nBisher ist keine MIDI-Nachricht angekommen (ausser evtl. Noten). Pruefen: In Cubase den MIDI-Eingang "
               "der Instrumentenspur (\"All MIDI Inputs\" oder das Geraet) - ein Geraet, das als Mackie Control bzw. "
               "MIDI Remote eingerichtet ist, geht an Cubase und nicht an die Spur. In der Standalone-Version: "
               "Options > Audio/MIDI Settings > MIDI-Eingang aktivieren.";
    else if (isShowingOtherMessage())
        tip << "\n\nZuletzt angekommen: " << MidiActivity::describe (shownActivity) << " - lernbar sind nur Controller (CC). "
               "Mackie-Control-Geraete senden fuer Fader Pitchbend (Kanal = Fader). Den Controller in einen CC-Modus "
               "umschalten (beim M-VAVE SMC-Mixer z.B. SHIFT + [ > ]).";

    setTooltip (tip);
}

void MidiLearnBox::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced (1.0f);
    const bool other = isShowingOtherMessage();
    const bool usable = ! other && isLearnable (shownController);

    g.setColour (panel);
    g.fillRoundedRectangle (area, 5.0f);
    g.setColour (usable ? accent : juce::Colour (0xFF3A404B));
    g.drawRoundedRectangle (area, 5.0f, 1.2f);

    auto textArea = getLocalBounds().reduced (6, 3);

    g.setFont (juce::FontOptions (11.0f));

    if (other)
    {
        // Es kommt MIDI an, aber kein CC - z.B. Fader eines Mackie-Control-Geraets (Pitchbend)
        g.setColour (juce::Colour (0xFFE8736B));
        g.drawText ("kein CC empfangen", textArea.removeFromTop (textArea.getHeight() / 2), juce::Justification::centred);
        g.setFont (juce::FontOptions (13.0f));
        g.setColour (text);
        g.drawText (MidiActivity::describe (shownActivity), textArea, juce::Justification::centred);
        return;
    }

    g.setColour (dimText);
    g.drawText ("MIDI Learn" + (shownCount > 0 ? "  (" + juce::String (shownCount) + ")" : juce::String()),
                textArea.removeFromTop (textArea.getHeight() / 2), juce::Justification::centred);

    g.setFont (juce::FontOptions (14.0f));
    g.setColour (usable ? text : dimText);
    g.drawText (shownController == timbreController ? juce::String ("CC 74 = Timbre")
                                                    : (usable ? "CC " + juce::String (shownController) + "  ziehen" : juce::String ("Regler bewegen")),
                textArea, juce::Justification::centred);
}

void MidiLearnBox::mouseDrag (const juce::MouseEvent& event)
{
    if (dragging || ! event.mouseWasDraggedSinceMouseDown())
        return;

    const auto cc = processor.getMidiMappings().getLastController();

    if (! isLearnable (cc) || isShowingOtherMessage())
        return;

    // Gleiche Kennung wie das MidiLearn-Feld von foleys_gui_magic: jeder Regler nimmt sie an
    if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
    {
        dragging = true;
        container->startDragging (foleys::IDs::dragCC + juce::String (cc), this);
    }
}

void MidiLearnBox::mouseUp (const juce::MouseEvent& event)
{
    const bool wasDragging = dragging;
    dragging = false;

    if (! wasDragging && ! event.mouseWasDraggedSinceMouseDown())
        showMenu();
}

void MidiLearnBox::showMenu()
{
    const auto entries = processor.getMidiMappings().getEntries();

    juce::PopupMenu menu;
    menu.addSectionHeader (entries.empty() ? "Keine Controller zugeordnet" : "Zuordnung entfernen");

    for (size_t i = 0; i < entries.size(); ++i)
        menu.addItem ((int) i + 1, "CC " + juce::String (entries[i].cc) + "   ->   " + entries[i].name);

    if (! entries.empty())
    {
        menu.addSeparator();
        menu.addItem (10000, "Alle Zuordnungen entfernen");
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                        [safeThis = juce::Component::SafePointer<MidiLearnBox> (this), entries] (int result)
                        {
                            if (safeThis == nullptr || result <= 0)
                                return;

                            auto& map = safeThis->processor.getMidiMappings();

                            if (result == 10000)
                                map.clear();
                            else if (result <= (int) entries.size())
                                map.remove (entries[(size_t) result - 1].cc, entries[(size_t) result - 1].parameterId);
                        });
}

//==============================================================================
MidiLearnBoxItem::MidiLearnBoxItem (foleys::MagicGUIBuilder& builder, const juce::ValueTree& node) : foleys::GuiItem (builder, node)
{
    if (auto* processor = dynamic_cast<PhysModSynthProcessor*> (builder.getMagicState().getProcessor()))
    {
        box = std::make_unique<MidiLearnBox> (*processor);
        addAndMakeVisible (box.get());
    }
}

} // namespace pms
