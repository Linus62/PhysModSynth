#pragma once

#include "live/LiveFaust.h"

#include <foleys_gui_magic/foleys_gui_magic.h>

#include <map>

class PhysModSynthProcessor;

namespace pms
{

/** Kurzform einer MIDI-Nachricht fuer die Anzeige beim Lernen (ohne Noten, ohne Takt/Active Sensing):
    Art << 16 | Kanal << 8 | Nummer. 0 = nichts Anzeigbares. */
struct MidiActivity
{
    enum Kind : juce::uint32 { none = 0, controller, pitchBend, channelPressure, polyPressure, programChange };

    static juce::uint32 encode (const juce::MidiMessage& m)
    {
        const auto pack = [&m] (Kind kind, int number)
        {
            return ((juce::uint32) kind << 16) | ((juce::uint32) m.getChannel() << 8) | (juce::uint32) (number & 0x7f);
        };

        if (m.isController())           return pack (controller, m.getControllerNumber());
        if (m.isPitchWheel())           return pack (pitchBend, 0);
        if (m.isChannelPressure())      return pack (channelPressure, 0);
        if (m.isAftertouch())           return pack (polyPressure, m.getNoteNumber());
        if (m.isProgramChange())        return pack (programChange, m.getProgramChangeNumber());
        return 0;
    }

    static Kind kindOf (juce::uint32 code)      { return (Kind) (code >> 16); }
    static int channelOf (juce::uint32 code)    { return (int) ((code >> 8) & 0xff); }
    static int numberOf (juce::uint32 code)     { return (int) (code & 0x7f); }

    /** z.B. "Pitchbend K3" */
    static juce::String describe (juce::uint32 code)
    {
        const auto channel = " " + TRANS ("Ch") + juce::String (channelOf (code));

        switch (kindOf (code))
        {
            case controller:      return "CC " + juce::String (numberOf (code)) + channel;
            case pitchBend:       return "Pitchbend" + channel;
            case channelPressure: return "Aftertouch" + channel;
            case polyPressure:    return "Poly-AT" + channel;
            case programChange:   return "Prog " + juce::String (numberOf (code) + 1) + channel;
            case none:
            default:              return {};
        }
    }
};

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

class MidiLearnBox;

/** Durchsichtige Ebene ueber dem ganzen Fenster (faengt keine Maus):
      - beim Ziehen des Lern-Felds: Rahmen um den Knopf unter der Maus und "CC 21 -> Name"
      - immer: kleines Schild "CC 21" an jedem zugeordneten Knopf
      - kurz nach einer neuen Zuordnung: der Knopf leuchtet auf
    Gehoert dem MidiLearnBox, das sie in den Plugin-Editor einhaengt. */
class MidiLearnOverlay final : public juce::Component,
                               private juce::Timer,
                               private juce::ComponentListener
{
public:
    MidiLearnOverlay (MidiLearnBox& box, PhysModSynthProcessor& processor);
    ~MidiLearnOverlay() override;

    void attachTo (juce::Component* editor);
    void paint (juce::Graphics&) override;

    struct Target
    {
        juce::String parameterId, name;
        juce::Rectangle<int> bounds;        // in Koordinaten des Editors
    };

    /** Alle Knoepfe, denen ein Controller zugeordnet werden kann (auch fuer Tests). */
    static std::vector<Target> findTargets (juce::Component& editor, PhysModSynthProcessor& processor);

private:
    void timerCallback() override;
    void componentMovedOrResized (juce::Component&, bool, bool) override;
    const Target* targetAt (juce::Point<int> position) const;

    MidiLearnBox& box;
    PhysModSynthProcessor& processor;
    juce::Component::SafePointer<juce::Component> editor;

    std::vector<Target> targets;
    std::map<juce::String, int> controllerOf;       // Regler-ID -> CC
    juce::String signature;                         // aendert sich -> neu zeichnen
    juce::String hoveredId, flashId;
    juce::uint32 flashStart = 0;
    bool wasDragging = false;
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
    ~MidiLearnBox() override;

    void paint (juce::Graphics&) override;
    void parentHierarchyChanged() override;

    bool isDragging() const                 { return dragging; }
    int getDraggedController() const;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void showMenu();
    void updateTooltip();
    bool isShowingOtherMessage() const;

    PhysModSynthProcessor& processor;
    int shownController = -1, shownCount = -1;
    juce::uint32 shownActivity = 0xffffffff;
    bool dragging = false;
    std::unique_ptr<MidiLearnOverlay> overlay;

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
