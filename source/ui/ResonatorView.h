#pragma once

#include "dsp/Resonator.h"
#include "synth/ResonatorVoice.h"

#include <foleys_gui_magic/foleys_gui_magic.h>

#include <array>
#include <span>

namespace pms
{

/** Animierte Darstellung des gewaehlten Resonators: schwingende Saiten, die Druckwelle
    im Rohr eines Blasinstruments, ein angeschlagener Stab.

    Welches Bild gezeichnet wird, legt das Modell selbst fest:  declare visual "...";
    in der .dsp-Datei ("string", "clarinet", "flute", "sax", "modal"). Die Bewegung folgt
    den klingenden Stimmen (Tonhoehe, Pegel, Druck) und den Reglern des Modells.
    Die Schwingung ist stark verlangsamt - tiefe Toene schwingen sichtbar langsamer. */
class ResonatorView final : public juce::Component,
                            private juce::Timer
{
public:
    ResonatorView (juce::AudioProcessorValueTreeState& state, std::span<const VoiceMonitor> monitors, LiveEngine& live);

    void paint (juce::Graphics&) override;

private:
    /** Geglaetteter Zustand einer Stimme, wie er gezeichnet wird. */
    struct Voice
    {
        float amp = 0.0f;           // 0..1, aus dem Pegel
        float pressure = 0.0f;      // 0..1
        float frequency = 220.0f;   // Hz
        float phase = 0.0f;         // verlangsamte Schwingungsphase
        float age = 100.0f;         // Sekunden seit dem letzten Anschlag
        float timbre = 0.5f;        // 0..1
        int channel = 0, note = 0;  // MIDI-Kanal und Taste
        int noteOns = 0;
    };

    struct Bore;

    void timerCallback() override;

    float param (const char* paramId, float fallback) const;
    bool isLiveModel() const;
    juce::String visualKind() const;
    const Voice* loudestVoice() const;
    float maxPressure() const;

    void paintString (juce::Graphics&, juce::Rectangle<float>, bool bowed);
    void paintWind (juce::Graphics&, juce::Rectangle<float>, const juce::String& kind);
    void paintModal (juce::Graphics&, juce::Rectangle<float>);
    void paintGeneric (juce::Graphics&, juce::Rectangle<float>);
    void paintNoteInfo (juce::Graphics&, juce::Rectangle<float>);

    juce::AudioProcessorValueTreeState& state;
    std::span<const VoiceMonitor> monitors;
    LiveEngine& live;
    std::atomic<float>* modelParam = nullptr;

    std::array<Voice, 32> voices;
    size_t numVoices = 0;
    int modelIndex = 0;
    double lastTime = 0.0;
    float breathPhase = 0.0f;       // laeuft mit dem Anblasdruck / Bogendruck

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResonatorView)
};

/** Bindet die Darstellung als <ResonatorView/> in foleys_gui_magic ein. */
class ResonatorViewItem final : public foleys::GuiItem
{
public:
    FOLEYS_DECLARE_GUI_FACTORY (ResonatorViewItem)

    ResonatorViewItem (foleys::MagicGUIBuilder& builder, const juce::ValueTree& node);

    void update() override {}
    juce::Component* getWrappedComponent() override  { return view.get(); }

private:
    std::unique_ptr<ResonatorView> view;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResonatorViewItem)
};

} // namespace pms
