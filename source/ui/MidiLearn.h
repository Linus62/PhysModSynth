#pragma once

#include "live/LiveFaust.h"

#include <foleys_gui_magic/foleys_gui_magic.h>

class PhysModSynthProcessor;

namespace pms
{

/** Zuordnung MIDI-Controller (CC) -> Regler.

    Die eigentliche Arbeit fuer Host-Parameter macht foleys_gui_magic (MidiParameterMapper):
    es fuehrt die Liste der Zuordnungen und setzt die Parameter im Audio-Thread. Diese Klasse
    ergaenzt, was dort fehlt:
      - Zuordnungen anzeigen, einzeln entfernen und alle loeschen
      - Speichern im Plugin-Zustand (DAW-Projekt)
      - Regler des Live-Modells (keine Host-Parameter): ID "Live:<regler>", an LiveEngine gemeldet
      - pro Regler nur ein Controller - eine neue Zuordnung ersetzt die alte

    Hinweis: foleys_gui_magic haelt die Liste einmal pro Prozess. Mehrere Instanzen des
    Plugins im selben Host teilen sich deshalb ihre Zuordnungen. */
class MidiMappings final : private juce::ValueTree::Listener
{
public:
    struct Entry
    {
        int cc = 0;
        juce::String parameterId;       // Host-Parameter-ID oder "Live:<regler>"
        juce::String name;              // Anzeigename
    };

    static constexpr const char* livePrefix = "Live:";

    explicit MidiMappings (PhysModSynthProcessor& processor);
    ~MidiMappings() override;

    std::vector<Entry> getEntries() const;
    void remove (int cc, const juce::String& parameterId);
    void clear();

    /** Fuer den Plugin-Zustand: "cc=parameter;cc=parameter". */
    juce::String toString() const;
    void fromString (const juce::String& text);

    /** Der zuletzt bewegte Controller (0 = noch keiner). */
    int getLastController() const;

private:
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override;
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override   { updateLiveMap(); }
    void updateLiveMap();
    juce::ValueTree mappings() const;

    PhysModSynthProcessor& processor;
    juce::ValueTree settings;           // globale Einstellungen von foleys_gui_magic
    bool changing = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiMappings)
};

/** Lern-Feld: zeigt den zuletzt bewegten Controller. Mit der Maus auf einen Regler ziehen
    = zuordnen; anklicken = Liste der Zuordnungen (zum Entfernen).
    In magic.xml als <MidiLearnBox/> verwendbar. */
class MidiLearnBox final : public juce::Component,
                           public juce::SettableTooltipClient,
                           private juce::Timer
{
public:
    explicit MidiLearnBox (PhysModSynthProcessor& processor);

    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void showMenu();

    PhysModSynthProcessor& processor;
    int shownController = -1, shownCount = -1;
    bool dragging = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiLearnBox)
};

class MidiLearnBoxItem final : public foleys::GuiItem
{
public:
    FOLEYS_DECLARE_GUI_FACTORY (MidiLearnBoxItem)

    MidiLearnBoxItem (foleys::MagicGUIBuilder& builder, const juce::ValueTree& node);

    void update() override {}
    juce::Component* getWrappedComponent() override  { return box.get(); }

private:
    std::unique_ptr<MidiLearnBox> box;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiLearnBoxItem)
};

} // namespace pms
