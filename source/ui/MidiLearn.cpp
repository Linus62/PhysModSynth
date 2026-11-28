#include "MidiLearn.h"

#include "PluginProcessor.h"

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
MidiLearnBox::MidiLearnBox (PhysModSynthProcessor& p) : processor (p)
{
    updateTooltip();
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    startTimerHz (10);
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
