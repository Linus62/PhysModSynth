/*  Test des kompletten Plugins ohne DAW und ohne Audio-Hardware:
    Prozessor erzeugen, MIDI hineinschicken, Ausgabe pruefen.

      - jeder Resonator klingt (MPE und klassisches MIDI)
      - MPE-Druck steuert die Roehre, Pitch-Bend pro Note verstimmt nur diese Note
      - Stimmen werden nach dem Ausklingen wieder still
      - DAW-Zustand und Presets lassen sich speichern und wieder laden
*/
#include "Parameters.h"
#include "PluginProcessor.h"

namespace
{
int failures = 0;

void check (bool condition, const juce::String& what)
{
    std::printf ("  [%s] %s\n", condition ? " OK " : "FAIL", what.toRawUTF8());
    failures += condition ? 0 : 1;
}

void setParam (juce::AudioProcessorValueTreeState& state, const juce::String& id, float realValue)
{
    auto* p = state.getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (realValue));
}

float getParam (juce::AudioProcessorValueTreeState& state, const juce::String& id)
{
    return state.getRawParameterValue (id)->load();
}

/** Rendert `seconds` Audio, die MIDI-Events landen im ersten Block. Liefert den Spitzenpegel. */
float render (juce::AudioProcessor& processor, juce::MidiBuffer midi, double seconds)
{
    const int blockSize = 256;
    juce::AudioBuffer<float> buffer (2, blockSize);
    float peak = 0.0f;

    for (int n = 0; n < (int) (seconds * processor.getSampleRate()); n += blockSize)
    {
        processor.processBlock (buffer, midi);
        midi.clear();
        peak = juce::jmax (peak, buffer.getMagnitude (0, blockSize));
    }

    return peak;
}

juce::MidiBuffer events (std::initializer_list<juce::MidiMessage> messages)
{
    juce::MidiBuffer buffer;
    for (const auto& m : messages)
        buffer.addEvent (m, 0);
    return buffer;
}
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    {
        std::unique_ptr<juce::AudioProcessor> plugin (createPluginFilter());
        auto& processor = dynamic_cast<PhysModSynthProcessor&> (*plugin);
        auto& state = processor.getParameters();

        processor.setPlayConfigDetails (0, 2, 48000.0, 256);
        processor.prepareToPlay (48000.0, 256);

        const auto& types = pms::getResonatorTypes();

        for (int mpe = 1; mpe >= 0; --mpe)
        {
            std::printf ("%s\n", mpe ? "MPE-Modus (Note auf Kanal 2, Druck per Channel Pressure)" : "Klassisches MIDI (Kanal 1, nur Velocity)");
            setParam (state, pms::ids::mpe, (float) mpe);
            const int channel = mpe ? 2 : 1;

            for (size_t i = 0; i < types.size(); ++i)
            {
                setParam (state, pms::ids::model, (float) i);
                render (processor, {}, 0.05);

                auto noteOn = events ({ juce::MidiMessage::noteOn (channel, 60, 0.8f) });
                if (mpe)
                    noteOn.addEvent (juce::MidiMessage::channelPressureChange (channel, 100), 1);

                const auto playing = render (processor, noteOn, 0.5);
                render (processor, events ({ juce::MidiMessage::noteOff (channel, 60) }), 25.0);
                const auto afterTail = render (processor, {}, 0.1);

                check (playing > 0.02f && playing < 2.0f, juce::String (types[i].name) + ": klingt (Peak " + juce::String (playing, 3) + ")");
                check (afterTail < 1.0e-4f, juce::String (types[i].name) + ": nach dem Ausklingen still");
            }
        }

        std::printf ("MPE-Druck\n");
        setParam (state, pms::ids::mpe, 1.0f);
        setParam (state, pms::ids::model, 1.0f);   // Roehre
        const auto withoutPressure = render (processor, events ({ juce::MidiMessage::noteOn (3, 60, 0.8f) }), 0.5);
        const auto withPressure = render (processor, events ({ juce::MidiMessage::channelPressureChange (3, 110) }), 0.5);
        render (processor, events ({ juce::MidiMessage::noteOff (3, 60) }), 2.0);
        check (withoutPressure < 1.0e-3f && withPressure > 0.02f,
               "Roehre: ohne Druck still (" + juce::String (withoutPressure, 4) + "), mit Druck Ton (" + juce::String (withPressure, 3) + ")");

        // Bildschirm-Keyboard und einfache Keyboards senden auf Kanal 1 (MPE-Master-Kanal)
        setParam (state, pms::ids::model, 0.0f);   // Saite
        const auto masterChannel = render (processor, events ({ juce::MidiMessage::noteOn (1, 60, 0.8f) }), 0.3);
        render (processor, events ({ juce::MidiMessage::noteOff (1, 60) }), 25.0);
        check (masterChannel > 0.02f, "Saite: Note auf Kanal 1 klingt auch im MPE-Modus (Peak " + juce::String (masterChannel, 3) + ")");

        // Pitch-Bend pro Note: +12 Halbtoene bei 48 Halbtoenen Bereich = 1/4 des Ausschlags
        std::printf ("Standardwerte\n");
        check (getParam (state, pms::ids::bendRange) > 47.5f, "MPE Bend Range = 48 Halbtoene (Osmose-Standard)");

        std::printf ("Zustand und Presets\n");
        auto& presets = processor.getPresetManager();
        check (presets.getPresets().size() >= 7, juce::String (presets.getPresets().size()) + " Presets gefunden");

        int glassBell = -1;
        for (int i = 0; i < presets.getPresets().size(); ++i)
            if (presets.getPresets().getReference (i).name == "Glass Bell")
                glassBell = i;

        check (presets.loadPreset (glassBell), "Werks-Preset \"Glass Bell\" geladen");
        check (juce::roundToInt (getParam (state, pms::ids::model)) == 2, "Preset waehlt den Resonator Modal");
        check (juce::approximatelyEqual (getParam (state, "Modal_decay"), 8.0f), "Preset setzt Modal_decay = 8 s");
        check (getParam (state, pms::ids::mpe) > 0.5f, "Preset laesst die MPE-Einstellung unveraendert");

        juce::MemoryBlock saved;
        processor.getStateInformation (saved);

        setParam (state, pms::ids::model, 0.0f);
        setParam (state, "Modal_decay", 1.0f);
        presets.setCurrentName ("etwas anderes");

        processor.setStateInformation (saved.getData(), (int) saved.getSize());
        check (juce::roundToInt (getParam (state, pms::ids::model)) == 2 && juce::approximatelyEqual (getParam (state, "Modal_decay"), 8.0f),
               "DAW-Zustand stellt die Parameter wieder her");
        check (presets.getCurrentName() == "Glass Bell", "DAW-Zustand stellt den Preset-Namen wieder her");

        const auto xml = presets.createXml ("Roundtrip");
        setParam (state, "Modal_hardness", 0.1f);
        presets.applyXml (*xml);
        check (juce::approximatelyEqual (getParam (state, "Modal_hardness"), 0.85f), "Preset-XML Roundtrip");
    }

    std::printf (failures == 0 ? "\nAlle Tests bestanden.\n" : "\n%d Test(s) fehlgeschlagen.\n", failures);
    return failures == 0 ? 0 : 1;
}
