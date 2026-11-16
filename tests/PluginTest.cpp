/*  Test des kompletten Plugins ohne DAW und ohne Audio-Hardware:
    Prozessor erzeugen, MIDI hineinschicken, Ausgabe pruefen.

      - jeder Resonator klingt (MPE und klassisches MIDI)
      - MPE-Druck steuert die Blasinstrumente, Pitch-Bend pro Note verstimmt nur diese Note
      - Stimmen werden nach dem Ausklingen wieder still
      - DAW-Zustand und Presets lassen sich speichern und wieder laden
*/
#include "Parameters.h"
#include "PluginProcessor.h"
#include "ui/FaustCodeView.h"

#if JUCE_WINDOWS
 #define NOMINMAX
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
#endif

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

/** Aufruf mit  --snapshots <Ordner>:  speichert je Resonator ein Bild des GUIs mit einem
    klingenden Akkord (z.B. fuer docs/screenshot.png). Es werden keine Tests ausgefuehrt. */
/** Laesst die Message-Loop eine Weile laufen (Timer, Repaints) - nur fuer die Snapshots. */
static void pumpMessages (int milliseconds)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) milliseconds;

    while (juce::Time::getMillisecondCounter() < end)
    {
       #if JUCE_WINDOWS
        MSG message;
        while (PeekMessage (&message, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage (&message);
            DispatchMessage (&message);
        }
       #endif
        juce::Thread::sleep (2);
    }
}

static int saveSnapshots (const juce::File& folder)
{
    std::unique_ptr<juce::AudioProcessor> plugin (createPluginFilter());
    auto& processor = dynamic_cast<PhysModSynthProcessor&> (*plugin);
    auto& state = processor.getParameters();

    processor.setPlayConfigDetails (0, 2, 48000.0, 256);
    processor.prepareToPlay (48000.0, 256);
    setParam (state, pms::ids::mpe, 0.0f);

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    editor->setVisible (true);
    editor->addToDesktop (0);
    folder.createDirectory();

    const auto& types = pms::getResonatorTypes();

    for (size_t i = 0; i < types.size(); ++i)
    {
        setParam (state, pms::ids::model, (float) i);
        render (processor, {}, 0.05);
        render (processor, events ({ juce::MidiMessage::noteOn (1, 48, 0.8f), juce::MidiMessage::noteOn (1, 55, 0.7f), juce::MidiMessage::noteOn (1, 64, 0.9f) }), 0.05);

        // Audio und GUI abwechselnd laufen lassen, damit Animation und Plots etwas zu zeigen haben
        for (int step = 0; step < 30; ++step)
        {
            render (processor, {}, 0.02);
            pumpMessages (20);
        }

        const auto image = editor->createComponentSnapshot (editor->getLocalBounds());
        const auto file = folder.getChildFile (juce::String (types[i].id) + ".png");
        file.deleteFile();

        if (juce::FileOutputStream stream (file); stream.openedOk())
            juce::PNGImageFormat().writeImageToStream (image, stream);

        std::printf ("  %s\n", file.getFullPathName().toRawUTF8());

        render (processor, events ({ juce::MidiMessage::allNotesOff (1) }), 0.3);
        pumpMessages (50);
    }

    // Fenster mit dem Faust-Code (Knopf "Faust Code")
    {
        pms::FaustCodeView codeView (state);
        codeView.setSize (860, 720);
        const auto file = folder.getChildFile ("FaustCode.png");
        file.deleteFile();

        if (juce::FileOutputStream stream (file); stream.openedOk())
            juce::PNGImageFormat().writeImageToStream (codeView.createComponentSnapshot (codeView.getLocalBounds()), stream);

        std::printf ("  %s\n", file.getFullPathName().toRawUTF8());
    }

    return 0;
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    if (argc == 3 && juce::String (argv[1]) == "--snapshots")
        return saveSnapshots (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[2])));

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

        std::printf ("MPE-Druck (Blasinstrumente: der Druck ist der Atem)\n");
        setParam (state, pms::ids::mpe, 1.0f);

        for (size_t i = 0; i < types.size(); ++i)
        {
            if (types[i].id != "Tube" && types[i].id != "Flute" && types[i].id != "Sax")
                continue;

            setParam (state, pms::ids::model, (float) i);
            render (processor, {}, 0.05);
            const auto withoutPressure = render (processor, events ({ juce::MidiMessage::noteOn (3, 60, 0.8f) }), 0.5);
            const auto withPressure = render (processor, events ({ juce::MidiMessage::channelPressureChange (3, 110) }), 0.5);
            render (processor, events ({ juce::MidiMessage::noteOff (3, 60) }), 3.0);
            check (withoutPressure < 1.0e-3f && withPressure > 0.02f,
                   juce::String (types[i].name) + ": ohne Druck still (" + juce::String (withoutPressure, 4) + "), mit Druck Ton (" + juce::String (withPressure, 3) + ")");
        }

        // Bildschirm-Keyboard und einfache Keyboards senden auf Kanal 1 (MPE-Master-Kanal)
        setParam (state, pms::ids::model, 0.0f);   // Saite
        const auto masterChannel = render (processor, events ({ juce::MidiMessage::noteOn (1, 60, 0.8f) }), 0.3);
        render (processor, events ({ juce::MidiMessage::noteOff (1, 60) }), 25.0);
        check (masterChannel > 0.02f, "Saite: Note auf Kanal 1 klingt auch im MPE-Modus (Peak " + juce::String (masterChannel, 3) + ")");

        // Pitch-Bend pro Note (Osmose: Taste seitlich bewegen). Bei 48 Halbtoenen Bereich
        // entspricht ein Halbton 1/48 des Ausschlags.
        std::printf ("MPE-Pitch-Bend pro Note\n");
        {
            // Energie des Signals bei einer Frequenz
            auto energyAt = [] (const std::vector<float>& x, double f)
            {
                double re = 0.0, im = 0.0;
                for (size_t i = 0; i < x.size(); ++i)
                {
                    const double w = 2.0 * juce::MathConstants<double>::pi * f * (double) i / 48000.0;
                    const double hann = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * (double) i / (double) (x.size() - 1));
                    re += hann * x[i] * std::cos (w);
                    im += hann * x[i] * std::sin (w);
                }
                return re * re + im * im;
            };

            auto record = [&] (juce::MidiBuffer midi, double seconds)
            {
                juce::AudioBuffer<float> buffer (2, 256);
                std::vector<float> samples;

                for (int n = 0; n < (int) (seconds * 48000.0); n += 256)
                {
                    processor.processBlock (buffer, midi);
                    midi.clear();
                    samples.insert (samples.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + 256);
                }

                return samples;
            };

            const double a4 = 440.0, semitone = std::pow (2.0, 1.0 / 12.0);
            const auto bendUp = juce::MidiMessage::pitchWheel (2, 8192 + 8192 / 48);
            const auto bendDown = juce::MidiMessage::pitchWheel (2, 8192 - 8192 / 48);
            const auto bendCentre = juce::MidiMessage::pitchWheel (2, 8192);

            for (size_t i = 0; i < types.size(); ++i)
            {
                setParam (state, pms::ids::model, (float) i);
                render (processor, {}, 0.05);

                auto start = events ({ bendCentre, juce::MidiMessage::noteOn (2, 69, 0.8f) });
                start.addEvent (juce::MidiMessage::channelPressureChange (2, 100), 1);
                record (start, 0.3);

                const auto straight = record ({}, 0.3);
                record (events ({ bendUp }), 0.15);
                const auto up = record ({}, 0.3);
                record (events ({ bendDown }), 0.15);
                const auto down = record ({}, 0.3);
                render (processor, events ({ juce::MidiMessage::noteOff (2, 69), bendCentre }), 25.0);

                check (energyAt (straight, a4) > 10.0 * energyAt (straight, a4 * semitone)
                         && energyAt (up, a4 * semitone) > 10.0 * energyAt (up, a4)
                         && energyAt (down, a4 / semitone) > 10.0 * energyAt (down, a4),
                       juce::String (types[i].name) + ": Taste nach rechts = Halbton hoeher, nach links = Halbton tiefer");
            }
        }

        // Das Bildschirm-Keyboard sendet auf Kanal 1 und kennt keinen Druck pro Note
        std::printf ("Bildschirm-Keyboard\n");
        {
            std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
            editor->setVisible (true);
            editor->addToDesktop (0);
            pumpMessages (100);

            std::function<juce::MidiKeyboardComponent* (juce::Component&)> find = [&] (juce::Component& c) -> juce::MidiKeyboardComponent*
            {
                if (auto* k = dynamic_cast<juce::MidiKeyboardComponent*> (&c))
                    return k;
                for (auto* child : c.getChildren())
                    if (auto* k = find (*child))
                        return k;
                return nullptr;
            };

            auto* keyboard = find (*editor);
            check (keyboard != nullptr, "Keyboard ist im GUI vorhanden");

            if (keyboard != nullptr)
            {
                const auto centre = editor->getLocalPoint (keyboard, keyboard->getLocalBounds().getCentre());
                auto* hit = editor->getComponentAt (centre);
                check (hit == keyboard || keyboard->isParentOf (hit),
                       "Mausklicks erreichen das Keyboard (trifft: " + juce::String (hit != nullptr ? typeid (*hit).name() : "nichts") + ")");
            }

            auto& keys = processor.getKeyboardState();

            for (int mpe = 1; mpe >= 0; --mpe)
            {
                setParam (state, pms::ids::mpe, (float) mpe);

                for (size_t i = 0; i < types.size(); ++i)
                {
                    setParam (state, pms::ids::model, (float) i);
                    render (processor, {}, 0.05);
                    keys.noteOn (1, 60, 0.8f);
                    const auto playing = render (processor, {}, 0.5);
                    keys.noteOff (1, 60, 0.0f);
                    render (processor, {}, 25.0);
                    check (playing > 0.02f, juce::String (types[i].name) + (mpe ? " (MPE)" : " (klassisch)") + ": Taste klingt (Peak " + juce::String (playing, 3) + ")");
                }
            }

            setParam (state, pms::ids::mpe, 1.0f);
        }

        std::printf ("Effekte\n");
        {
            // Spitzenpegel links/rechts einer kurzen Saiten-Note, danach Ausklang abwarten
            auto playNote = [&] (int note, double tailSeconds)
            {
                const int blockSize = 256;
                juce::AudioBuffer<float> buffer (2, blockSize);
                auto midi = events ({ juce::MidiMessage::noteOn (1, note, 0.8f) });
                float left = 0.0f, right = 0.0f;

                for (int n = 0; n < 48000 / 4; n += blockSize)
                {
                    processor.processBlock (buffer, midi);
                    midi.clear();
                    left = juce::jmax (left, buffer.getMagnitude (0, 0, blockSize));
                    right = juce::jmax (right, buffer.getMagnitude (1, 0, blockSize));
                }

                render (processor, events ({ juce::MidiMessage::noteOff (1, note) }), tailSeconds);
                return std::pair<float, float> (left, right);
            };

            setParam (state, pms::ids::model, 0.0f);   // Saite
            const auto dry = playNote (60, 25.0);
            check (std::abs (dry.first - dry.second) < 1.0e-4f, "ohne Effekte: links = rechts");

            setParam (state, pms::ids::pan, 1.0f);
            render (processor, {}, 0.1);               // Regler wird ueber 30 ms geglaettet
            const auto panned = playNote (60, 25.0);
            check (panned.first < 1.0e-3f && panned.second > 0.02f, "Pan ganz rechts: links still (" + juce::String (panned.first, 4) + ")");
            setParam (state, pms::ids::pan, 0.0f);

            setParam (state, pms::ids::spread, 1.0f);
            const auto low = playNote (36, 25.0);
            const auto high = playNote (84, 25.0);
            check (low.first > 2.0f * low.second && high.second > 2.0f * high.first, "Spread: tiefe Note links, hohe Note rechts");
            setParam (state, pms::ids::spread, 0.0f);

            // Hall, Echo und Chorus: bleiben stabil, klingen laenger nach und verstummen wieder
            setParam (state, pms::ids::chorusMix, 0.5f);
            setParam (state, pms::ids::delayMix, 0.5f);
            setParam (state, pms::ids::delayFeedback, 0.6f);
            setParam (state, pms::ids::reverbMix, 0.6f);
            setParam (state, pms::ids::reverbSize, 0.8f);
            setParam (state, "String_release", 0.02f);

            const auto wet = render (processor, events ({ juce::MidiMessage::noteOn (1, 60, 0.8f) }), 0.2);
            render (processor, events ({ juce::MidiMessage::noteOff (1, 60) }), 0.5);
            const auto tail = render (processor, {}, 0.3);
            render (processor, {}, 30.0);
            const auto silence = render (processor, {}, 0.1);
            check (wet > 0.02f && wet < 2.0f, "Chorus + Delay + Reverb: Pegel im Rahmen (Peak " + juce::String (wet, 3) + ")");
            check (tail > 1.0e-3f, "Effekte klingen nach dem Loslassen nach (" + juce::String (tail, 4) + ")");
            check (silence < 1.0e-4f, "Effekt-Ausklang verstummt");

            for (const auto& id : { pms::ids::chorusMix, pms::ids::delayMix, pms::ids::reverbMix })
                setParam (state, id, 0.0f);

            setParam (state, "String_release", 0.25f);
        }

        std::printf ("Standardwerte\n");
        check (getParam (state, pms::ids::bendRange) > 47.5f, "MPE Bend Range = 48 Halbtoene (Osmose-Standard)");

        std::printf ("Zustand und Presets\n");
        auto& presets = processor.getPresetManager();
        check (presets.getPresets().size() >= 9, juce::String (presets.getPresets().size()) + " Presets gefunden");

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
