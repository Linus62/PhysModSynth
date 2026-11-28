/*  Test des kompletten Plugins ohne DAW und ohne Audio-Hardware:
    Prozessor erzeugen, MIDI hineinschicken, Ausgabe pruefen.

      - jeder Resonator klingt (MPE und klassisches MIDI)
      - MPE-Druck steuert die Blasinstrumente, Pitch-Bend pro Note verstimmt nur diese Note
      - Stimmen werden nach dem Ausklingen wieder still
      - DAW-Zustand und Presets lassen sich speichern und wieder laden
*/
#include "Language.h"
#include "Parameters.h"
#include "PluginProcessor.h"
#include "ui/FaustCodeView.h"
#include "ui/ResonatorPanel.h"

#include <map>
#include <set>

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
        pms::FaustCodeView codeView (processor);
        codeView.setSize (1480, 800);

        auto save = [&] (juce::Component& component, const char* name)
        {
            pumpMessages (100);

            for (int i = 0; i < 1000 && codeView.getDiagramView().isBusy(); ++i)
                pumpMessages (10);
            const auto file = folder.getChildFile (name);
            file.deleteFile();

            if (juce::FileOutputStream stream (file); stream.openedOk())
                juce::PNGImageFormat().writeImageToStream (component.createComponentSnapshot (component.getLocalBounds()), stream);

            std::printf ("  %s\n", file.getFullPathName().toRawUTF8());
        };

        setParam (state, pms::ids::model, 3.0f);
        save (codeView, "FaustCode.png");

        // Live-Modell: einmal mit laufendem, einmal mit fehlerhaftem Code
        const auto flute = PhysModSynthProcessor::getModelSource ("Flute");
        setParam (state, pms::ids::model, (float) types.size());
        processor.getLive().compile (flute);
        save (codeView, "FaustCodeLive.png");
        processor.getLive().compile (flute.replace ("process = flute", "process = floete"));
        save (codeView, "FaustCodeLiveError.png");

        // ... und das Hauptfenster mit dem Live-Modell
        processor.getLive().compile (PhysModSynthProcessor::getModelSource ("Sax"));
        render (processor, events ({ juce::MidiMessage::noteOn (1, 55, 0.8f) }), 0.05);

        for (int step = 0; step < 30; ++step)
        {
            render (processor, {}, 0.02);
            pumpMessages (20);
        }

        save (*editor, "Live.png");

        // MIDI Learn: zugeordnete Knoepfe tragen ein Schild "CC n"
        setParam (state, pms::ids::model, 3.0f);
        processor.getMidiMappings().clear();
        processor.mapMidiController (21, pms::ids::reverbMix);
        processor.mapMidiController (22, "Flute_brightness");
        pumpMessages (1500);
        save (*editor, "MidiLearn.png");
        processor.getMidiMappings().clear();

        // Auf Deutsch: Hauptfenster (neu aufgebaut) und Code-Fenster
        pms::lang::setForTests (pms::lang::Choice::german);
        setParam (state, pms::ids::model, 5.0f);       // Violine
        editor.reset (processor.createEditor());
        editor->setVisible (true);
        editor->addToDesktop (0);
        save (*editor, "Deutsch.png");

        // Wie beim Umschalten der Sprache: Oberflaeche neu aufbauen
        if (auto* magicEditor = dynamic_cast<foleys::MagicPluginEditor*> (editor.get()))
        {
            magicEditor->getGUIBuilder().updateComponents();
            magicEditor->resized();
            save (*editor, "Umgeschaltet.png");
        }
        {
            pms::FaustCodeView germanCode (processor);
            germanCode.setSize (1480, 800);
            save (germanCode, "FaustCodeDeutsch.png");
        }
        pms::lang::setForTests (pms::lang::Choice::english);
    }

    return 0;
}

/** Zweisprachige Oberflaeche: hat jeder Text im Code (TRANS ("...")) und jeder Modell-, Korpus- und
    Tooltip-Text eine deutsche Uebersetzung - und gibt es in de.txt keine veralteten Eintraege? */
static void checkTranslations()
{
    std::printf ("Sprache / Uebersetzung\n");

    // Schluessel aus de.txt - gleiche Regeln wie juce::LocalisedStrings
    auto unescape = [] (const juce::String& s)
    {
        return s.replace ("\\\"", "\"").replace ("\\'", "'").replace ("\\t", "\t").replace ("\\r", "\r").replace ("\\n", "\n");
    };

    auto findCloseQuote = [] (const juce::String& text, int start)
    {
        for (int i = start; i < text.length(); ++i)
            if (text[i] == '"' && (i == 0 || text[i - 1] != '\\'))
                return i;
        return text.length();
    };

    std::map<juce::String, juce::String> german;
    std::set<juce::String> external;        // Texte aus JUCE (Options-Dialog), ab "// @extern"
    bool inExternalSection = false;
    int duplicates = 0;

    for (const auto& rawLine : juce::StringArray::fromLines (pms::lang::getGermanTranslationFile()))
    {
        const auto line = rawLine.trim();

        if (line.startsWith ("//") && line.contains ("@extern"))
            inExternalSection = true;

        if (! line.startsWithChar ('"'))
            continue;

        if (inExternalSection)
            external.insert (unescape (line.substring (1, findCloseQuote (line, 1))));

        const auto close = findCloseQuote (line, 1);
        const auto open = findCloseQuote (line, close + 1);
        const auto key = unescape (line.substring (1, close));
        duplicates += german.count (key) > 0 ? 1 : 0;
        german[key] = unescape (line.substring (open + 1, findCloseQuote (line, open + 1)));
    }

    check (german.size() > 100 && duplicates == 0,
           "de.txt: " + juce::String ((int) german.size()) + " Eintraege, " + juce::String (duplicates) + " doppelt");

    // Benutzte Texte: TRANS ("...") im Quellcode (C++-Escapes aufloesen) ...
    std::set<juce::String> used;
    const juce::File sourceDir (PMS_SOURCE_DIR "/source");

    for (const auto& file : sourceDir.findChildFiles (juce::File::findFiles, true, "*.cpp;*.h"))
    {
        const auto text = file.loadFileAsString();

        for (int pos = text.indexOf ("TRANS (\""); pos >= 0; pos = text.indexOf (pos + 1, "TRANS (\""))
        {
            juce::String literal;

            for (int i = pos + 8; i < text.length() && text[i] != '"'; ++i)
            {
                if (text[i] == '\\' && i + 1 < text.length())
                {
                    const auto c = text[++i];
                    literal << (c == 'n' ? juce::String ("\n") : c == 't' ? juce::String ("\t") : juce::String::charToString (c));
                }
                else
                {
                    literal << juce::String::charToString (text[i]);
                }
            }

            used.insert (literal);
        }
    }

    // ... und Texte aus den Modellen, die zur Laufzeit uebersetzt werden
    for (const auto& type : pms::getResonatorTypes())
    {
        used.insert (juce::String::fromUTF8 (type.name.c_str()));
        used.insert (juce::String::fromUTF8 (type.description.c_str()));

        for (const auto& p : type.params)
            if (! p.tooltip.empty())
                used.insert (juce::String::fromUTF8 (p.tooltip.c_str()));
    }

    for (const auto& name : pms::BodyConvolution::getTypeNames())
        used.insert (name);

    used.insert (pms::LiveEngine::modelName);

    juce::StringArray missing, unused;

    for (const auto& text : used)
        if (german.count (text) == 0)
            missing.add (text);

    for (const auto& [key, value] : german)
        if (used.count (key) == 0 && external.count (key) == 0)
            unused.add (key);

    check (missing.isEmpty(), "alle " + juce::String ((int) used.size()) + " Texte haben eine deutsche Uebersetzung"
                                  + (missing.isEmpty() ? juce::String() : "; fehlt:\n      \"" + missing.joinIntoString ("\"\n      \"") + "\""));
    check (unused.isEmpty(), "keine veralteten Eintraege in de.txt"
                                 + (unused.isEmpty() ? juce::String() : ":\n      \"" + unused.joinIntoString ("\"\n      \"") + "\""));

    // Umschalten wirkt; ein auf Deutsch geladenes Plugin hat deutsche Auswahl-Namen
    pms::lang::setForTests (pms::lang::Choice::german);
    const auto back = TRANS ("Back");
    {
        std::unique_ptr<juce::AudioProcessor> germanPlugin (createPluginFilter());
        auto& germanState = dynamic_cast<PhysModSynthProcessor&> (*germanPlugin).getParameters();
        const auto* model = dynamic_cast<juce::AudioParameterChoice*> (germanState.getParameter (pms::ids::model));
        const auto* body = dynamic_cast<juce::AudioParameterChoice*> (germanState.getParameter (pms::ids::bodyType));
        check (model != nullptr && body != nullptr && model->choices.contains ("Violine") && body->choices.contains ("Gitarre"),
               "Plugin auf Deutsch: Auswahl " + (model != nullptr ? model->choices.joinIntoString (", ") : juce::String()));
    }
    pms::lang::setForTests (pms::lang::Choice::english);
    check (back == juce::String::fromUTF8 ("Zur\xc3\xbc" "ck") && TRANS ("Back") == "Back", "Umschalten: \"Back\" = \"" + back + "\" auf Deutsch");
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    // Tests und Snapshots auf Englisch, unabhaengig von der Einstellung des Benutzers
    pms::lang::setForTests (pms::lang::Choice::english);

    if (argc == 3 && juce::String (argv[1]) == "--snapshots")
        return saveSnapshots (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[2])));

    checkTranslations();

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
            if (types[i].id != "Tube" && types[i].id != "Flute" && types[i].id != "Sax" && types[i].id != "Violin" && types[i].id != "Brass")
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

        // Live-Modell: Faust-Code wird im laufenden Plugin uebersetzt
        std::printf ("Live-Modell (Faust zur Laufzeit)\n");

        if (! pms::LiveEngine::isAvailable())
        {
            std::printf ("  [ -- ] uebersprungen: %s\n", pms::LiveEngine::getUnavailableReason().toRawUTF8());
        }
        else
        {
            auto& live = processor.getLive();
            const auto liveIndex = (float) types.size();

            auto playLive = [&]
            {
                const auto peak = render (processor, events ({ juce::MidiMessage::noteOn (1, 60, 0.8f) }), 0.5);
                render (processor, events ({ juce::MidiMessage::noteOff (1, 60) }), 25.0);
                return peak;
            };

            setParam (state, pms::ids::mpe, 0.0f);
            setParam (state, pms::ids::model, liveIndex);
            render (processor, {}, 0.05);
            check (live.getProgram() != nullptr, "Wahl des Live-Modells uebersetzt den Ausgangscode (" + live.getMessages() + ")");
            check (playLive() > 0.02f, "Ausgangscode (Saite) klingt");

            const auto flute = PhysModSynthProcessor::getModelSource ("Flute");
            check (live.compile (flute), "Floete live uebersetzt: " + live.getMessages());
            check (live.getProgram() != nullptr && live.getProgram()->params.size() == 6 && live.getProgram()->visual == "flute",
                   "Regler und Metadaten aus dem Code gelesen (6 Regler, visual = flute)");
            const auto flutePeak = playLive();
            check (flutePeak > 0.02f && flutePeak < 2.0f, "Live-Floete klingt (Peak " + juce::String (flutePeak, 3) + ")");

            // Fehlerhafter Code darf das klingende Modell nicht ersetzen
            const auto broken = flute.replace ("process = flute", "process = fluteXYZ");
            check (! live.compile (broken), "fehlerhafter Code wird abgelehnt");
            check (live.getMessages().contains ("fluteXYZ"), "Fehlermeldung nennt das Problem: " + live.getMessages().upToFirstOccurrenceOf ("\n", false, false));
            check (live.getRunningCode() == flute && live.getDraft() == broken, "es laeuft weiter die letzte gute Version, der Entwurf bleibt im Editor");
            check (playLive() > 0.02f, "... und sie klingt weiterhin");

            check (! live.compile ("import(\"stdfaust.lib\");\nprocess = _ : fi.lowpass(1, 1000);\n"), "Code mit Audio-Eingang wird abgelehnt");

            // Regler des Live-Modells
            int breathNoise = -1;
            for (size_t i = 0; i < live.getProgram()->params.size(); ++i)
                if (live.getProgram()->params[i].id == "breath_noise")
                    breathNoise = (int) i;

            live.setValue (breathNoise, 0.9f);

            // Zurueck zur vorherigen Version
            const auto sax = PhysModSynthProcessor::getModelSource ("Sax");
            check (live.compile (sax) && playLive() > 0.02f, "Saxophon live uebersetzt und klingt");
            check (live.revertToPrevious() && live.getRunningCode() == flute, "Zurueck: vorherige Version (Floete) laeuft wieder");

            // Zustand speichern und laden
            live.setValue (breathNoise, 0.9f);
            juce::MemoryBlock liveState;
            processor.getStateInformation (liveState);
            live.compile (sax);
            processor.setStateInformation (liveState.getData(), (int) liveState.getSize());
            pumpMessages (300);
            check (live.getRunningCode() == flute, "DAW-Zustand stellt den Live-Code wieder her");
            check (std::abs (live.getValue (breathNoise) - 0.9f) < 1.0e-3f, "... und die Reglerwerte (Breath Noise = " + juce::String (live.getValue (breathNoise), 2) + ")");
            check (playLive() > 0.02f, "... und es klingt");

            // Ein festes Modell ist vom Live-Modell unberuehrt
            setParam (state, pms::ids::model, 0.0f);
            render (processor, {}, 0.05);
            const auto fixedPeak = render (processor, events ({ juce::MidiMessage::noteOn (1, 60, 0.8f) }), 0.3);
            render (processor, events ({ juce::MidiMessage::noteOff (1, 60) }), 25.0);
            check (fixedPeak > 0.02f, "feste Modelle klingen unveraendert");
            setParam (state, pms::ids::mpe, 1.0f);
        }

        // MIDI Learn: Controller -> Regler
        std::printf ("MIDI Learn\n");
        {
            auto& map = processor.getMidiMappings();
            map.clear();

            auto sendController = [&] (int cc, int value)
            {
                render (processor, events ({ juce::MidiMessage::controllerEvent (1, cc, value) }), 0.02);
            };

            setParam (state, pms::ids::reverbMix, 0.0f);
            processor.mapMidiController (21, pms::ids::reverbMix);
            processor.mapMidiController (22, "Flute_brightness");
            sendController (21, 127);
            sendController (22, 0);
            check (getParam (state, pms::ids::reverbMix) > 0.99f, "CC 21 bewegt den Effekt-Regler Reverb Mix");
            check (getParam (state, "Flute_brightness") < 0.01f, "CC 22 bewegt einen Regler eines festen Modells");
            check (map.getLastController() == 22, "der zuletzt bewegte Controller wird gemeldet");

            // Anzeige, was ankommt: Mackie-Control-Fader senden Pitchbend statt CC
            using Activity = pms::MidiActivity;
            check (Activity::kindOf (processor.getLastMidiActivity()) == Activity::controller && Activity::numberOf (processor.getLastMidiActivity()) == 22,
                   "letzte MIDI-Nachricht: " + Activity::describe (processor.getLastMidiActivity()));
            render (processor, events ({ juce::MidiMessage::pitchWheel (3, 12000) }), 0.02);
            check (Activity::kindOf (processor.getLastMidiActivity()) == Activity::pitchBend && Activity::channelOf (processor.getLastMidiActivity()) == 3,
                   "Pitchbend wird erkannt und angezeigt: " + Activity::describe (processor.getLastMidiActivity()));
            render (processor, events ({ juce::MidiMessage::pitchWheel (3, 8192), juce::MidiMessage::noteOn (1, 60, 0.5f), juce::MidiMessage::noteOff (1, 60) }), 0.02);
            check (Activity::kindOf (processor.getLastMidiActivity()) == Activity::pitchBend, "Noten aendern die Anzeige nicht");

            processor.mapMidiController (23, pms::ids::reverbMix);
            check (map.getEntries().size() == 2, "pro Regler nur ein Controller: neue Zuordnung ersetzt die alte");
            sendController (21, 0);
            check (getParam (state, pms::ids::reverbMix) > 0.99f, "... der alte Controller wirkt nicht mehr");

            if (pms::LiveEngine::isAvailable())
            {
                auto& live = processor.getLive();
                setParam (state, pms::ids::model, (float) types.size());
                live.compile (PhysModSynthProcessor::getModelSource ("Flute"));
                render (processor, {}, 0.05);

                int brightness = -1;
                for (size_t i = 0; i < live.getProgram()->params.size(); ++i)
                    if (live.getProgram()->params[i].id == "brightness")
                        brightness = (int) i;

                processor.mapMidiController (24, juce::String (pms::MidiMappings::livePrefix) + "brightness");
                sendController (24, 127);
                check (live.getValue (brightness) > 0.99f, "CC 24 bewegt einen Regler des Live-Modells");

                live.compile (PhysModSynthProcessor::getModelSource ("Flute").replace ("0.55", "0.5"));
                render (processor, {}, 0.05);
                sendController (24, 0);
                check (live.getValue (brightness) < 0.01f, "... auch nach dem Neu-Uebersetzen des Codes");
                setParam (state, pms::ids::model, 0.0f);
            }

            // Ziehen des Lern-Felds auf einen Resonator-Knopf: das Panel nennt den Regler unter der Maus
            {
                std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
                editor->setVisible (true);
                editor->addToDesktop (0);
                setParam (state, pms::ids::model, 3.0f);   // Floete: 6 Knoepfe
                pumpMessages (100);

                std::function<pms::ResonatorPanelItem* (juce::Component&)> find = [&] (juce::Component& c) -> pms::ResonatorPanelItem*
                {
                    if (auto* item = dynamic_cast<pms::ResonatorPanelItem*> (&c))
                        return item;
                    for (auto* child : c.getChildren())
                        if (auto* item = find (*child))
                            return item;
                    return nullptr;
                };

                juce::String first, last, outside;

                if (auto* item = find (*editor))
                {
                    const auto bounds = item->getLocalBounds();
                    first = item->getControlledParameterID ({ bounds.getWidth() / 12, bounds.getCentreY() + 10 });
                    last = item->getControlledParameterID ({ bounds.getWidth() * 11 / 12, bounds.getCentreY() + 10 });
                    outside = item->getControlledParameterID ({ bounds.getCentreX(), 4 });
                }

                check (first == "Flute_attack" && last == "Flute_vibrato" && outside.isEmpty(),
                       "Resonator-Knoepfe sind Ziel fuer MIDI Learn (links: " + first + ", rechts: " + last + ")");

                // Wie JUCE beim Loslassen das Ziel sucht: Komponente unter der Maus, dann die Eltern hinauf
                if (auto* item = find (*editor))
                {
                    std::vector<juce::Slider*> sliders;
                    std::function<void (juce::Component&)> collect = [&] (juce::Component& c)
                    {
                        if (auto* s = dynamic_cast<juce::Slider*> (&c))
                            sliders.push_back (s);
                        for (auto* child : c.getChildren())
                            collect (*child);
                    };
                    collect (*item);
                    int hits = 0;

                    for (auto* slider : sliders)
                    {
                        const auto screen = slider->localPointToGlobal (slider->getLocalBounds().getCentre());
                        auto* hit = editor->getComponentAt (editor->getLocalPoint (nullptr, screen));
                        juce::DragAndDropTarget* target = nullptr;
                        juce::Component* targetComponent = nullptr;
                        const juce::DragAndDropTarget::SourceDetails probe (foleys::IDs::dragCC + "30", editor.get(), {});

                        for (; hit != nullptr && target == nullptr; hit = hit->getParentComponent())
                            if (auto* t = dynamic_cast<juce::DragAndDropTarget*> (hit); t != nullptr && t->isInterestedInDragSource (probe))
                                target = t, targetComponent = hit;

                        if (targetComponent == item && item->getControlledParameterID (item->getLocalPoint (nullptr, screen)).startsWith ("Flute_"))
                            ++hits;
                    }

                    // Anzeige beim Ziehen und "CC"-Schilder: die Ebene kennt alle Knoepfe
                    const auto targets = pms::MidiLearnOverlay::findTargets (*editor, processor);
                    int resonatorTargets = 0;
                    bool reverbFound = false;

                    for (const auto& t : targets)
                    {
                        resonatorTargets += t.parameterId.startsWith ("Flute_") ? 1 : 0;
                        reverbFound = reverbFound || (t.parameterId == pms::ids::reverbMix && ! t.bounds.isEmpty());
                    }

                    check (resonatorTargets == 6 && reverbFound,
                           "MIDI-Learn-Anzeige kennt " + juce::String ((int) targets.size()) + " Knoepfe (6 Resonator-Knoepfe, Reverb Mix)");

                    check (hits == (int) sliders.size() && hits == 6,
                           "Loslassen ueber jedem Resonator-Knopf trifft das Panel und dessen Regler (" + juce::String (hits) + " von " + juce::String ((int) sliders.size()) + ")");
                }
                setParam (state, pms::ids::model, 0.0f);
            }

            // Zuordnungen gehoeren zum Plugin-Zustand
            const auto before = map.toString();
            juce::MemoryBlock mappingState;
            processor.getStateInformation (mappingState);
            map.clear();
            check (map.getEntries().empty(), "alle Zuordnungen entfernt");
            processor.setStateInformation (mappingState.getData(), (int) mappingState.getSize());
            pumpMessages (100);
            check (map.toString() == before && before.isNotEmpty(), "DAW-Zustand stellt die Zuordnungen wieder her (" + before + ")");

            map.remove (23, pms::ids::reverbMix);
            setParam (state, pms::ids::reverbMix, 0.0f);
            sendController (23, 127);
            check (getParam (state, pms::ids::reverbMix) < 0.01f, "einzelne Zuordnung entfernt");

            map.clear();
            setParam (state, "Flute_brightness", 0.5f);
            render (processor, {}, 1.0);
        }

        // Body-Faltung: Korpus-Impulsantwort auf der Summe aller Stimmen
        std::printf ("Body-Faltung\n");
        {
            auto& body = processor.getBody();
            int violin = -1;
            for (size_t i = 0; i < types.size(); ++i)
                if (types[i].id == "Violin")
                    violin = (int) i;

            setParam (state, pms::ids::mpe, 0.0f);
            setParam (state, pms::ids::model, (float) violin);

            auto record = [&] (double seconds)
            {
                juce::AudioBuffer<float> buffer (2, 256);
                std::vector<float> samples;
                auto midi = events ({ juce::MidiMessage::noteOn (1, 67, 0.8f) });

                for (int n = 0; n < (int) (seconds * 48000.0); n += 256)
                {
                    processor.processBlock (buffer, midi);
                    midi.clear();
                    samples.insert (samples.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + 256);
                }

                render (processor, events ({ juce::MidiMessage::noteOff (1, 67) }), 25.0);
                return samples;
            };

            const auto dry = record (0.6);

            for (int type = 0; type < 3; ++type)
            {
                setParam (state, pms::ids::bodyType, (float) type);
                setParam (state, pms::ids::bodyMix, 1.0f);
                body.updateNow();
                pumpMessages (300);                         // Convolution laedt im Hintergrund
                render (processor, {}, 0.2);

                const auto wet = record (0.6);
                double difference = 0.0, energy = 0.0, wetEnergy = 0.0;
                float peak = 0.0f;
                bool finite = true;

                for (size_t i = 0; i < wet.size() && i < dry.size(); ++i)
                {
                    difference += (wet[i] - dry[i]) * (wet[i] - dry[i]);
                    energy += dry[i] * dry[i];
                    wetEnergy += wet[i] * wet[i];
                    peak = std::max (peak, std::abs (wet[i]));
                    finite = finite && std::isfinite (wet[i]);
                }

                const auto silence = render (processor, {}, 0.1);
                check (finite && peak > 0.02f && peak < 2.0f && difference > 0.05 * energy && silence < 1.0e-4f,
                       "Korpus " + pms::BodyConvolution::getTypeNames()[type] + ": veraendert den Klang, Peak " + juce::String (peak, 3)
                         + ", Lautheit " + juce::String (10.0 * std::log10 ((wetEnergy + 1.0e-12) / (energy + 1.0e-12)), 1) + " dB, danach still (" + body.getStatus() + ")");
            }

            // Eigene Impulsantwort als WAV-Datei
            const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PhysModSynthTest");
            folder.deleteRecursively();
            folder.createDirectory();
            const auto wav = folder.getChildFile ("Korpus.wav");

            {
                auto ir = pms::BodyConvolution::createBuiltIn (2, 48000.0);
                std::unique_ptr<juce::OutputStream> stream (wav.createOutputStream());
                juce::WavAudioFormat format;
                std::unique_ptr<juce::AudioFormatWriter> writer (format.createWriterFor (stream.get(), 48000.0, 2, 24, {}, 0));

                if (writer != nullptr)
                {
                    stream.release();
                    writer->writeFromAudioSampleBuffer (ir, 0, ir.getNumSamples());
                }
            }

            body.setFile (wav);
            setParam (state, pms::ids::bodyType, (float) pms::BodyConvolution::fileType);
            body.updateNow();
            pumpMessages (300);
            render (processor, {}, 0.2);
            const auto fromFile = record (0.4);
            float filePeak = 0.0f;
            for (auto s : fromFile)
                filePeak = std::max (filePeak, std::abs (s));
            check (body.getStatus() == "Korpus.wav" && filePeak > 0.02f && filePeak < 2.0f,
                   "eigene WAV-Datei als Korpus (" + body.getStatus() + ", Peak " + juce::String (filePeak, 3) + ")");

            // Preset und DAW-Zustand merken sich die Datei
            auto& presetManager = processor.getPresetManager();
            const auto xml = presetManager.createXml ("Body-Test");
            body.setFile ({});
            presetManager.applyXml (*xml);
            check (body.getFile() == wav, "Preset speichert die Korpus-Datei");

            juce::MemoryBlock bodyState;
            processor.getStateInformation (bodyState);
            body.setFile ({});
            processor.setStateInformation (bodyState.getData(), (int) bodyState.getSize());
            check (body.getFile() == wav, "DAW-Zustand speichert die Korpus-Datei");

            body.setFile ({});
            setParam (state, pms::ids::bodyMix, 0.0f);
            setParam (state, pms::ids::bodyType, 0.0f);
            setParam (state, pms::ids::model, 0.0f);
            setParam (state, pms::ids::mpe, 1.0f);
            render (processor, {}, 0.5);
        }

        // Eigene Instrumente: .dsp-Dateien im Benutzerordner, ohne neu zu bauen
        std::printf ("Eigene Instrumente\n");

        if (pms::LiveEngine::isAvailable())
        {
            auto& live = processor.getLive();
            const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PhysModSynthTest").getChildFile ("Instruments");
            folder.deleteRecursively();
            folder.createDirectory();
            pms::LiveEngine::setUserInstrumentFolder (folder);

            const auto horn = folder.getChildFile ("Mein Horn.dsp");
            horn.replaceWithText (PhysModSynthProcessor::getModelSource ("Brass").replace ("\"Trumpet\"", "\"Mein Horn\""));
            folder.getChildFile ("Zweite Floete.dsp").replaceWithText (PhysModSynthProcessor::getModelSource ("Flute"));
            folder.getChildFile ("keine.txt").replaceWithText ("x");

            const auto list = pms::LiveEngine::getUserInstruments();
            check (list.size() == 2 && list[0] == horn, "Ordner wird gelesen (" + juce::String (list.size()) + " .dsp-Dateien)");

            setParam (state, pms::ids::mpe, 0.0f);
            setParam (state, pms::ids::model, (float) types.size());
            check (live.loadFile (horn) && live.getCurrentFile() == horn && live.getProgram()->name == "Mein Horn",
                   "Datei geladen und uebersetzt: " + live.getMessages().upToFirstOccurrenceOf ("\n", false, false));
            const auto hornPeak = render (processor, events ({ juce::MidiMessage::noteOn (1, 62, 0.9f) }), 0.5);
            render (processor, events ({ juce::MidiMessage::noteOff (1, 62) }), 25.0);
            check (hornPeak > 0.02f && hornPeak < 2.0f, "eigenes Instrument klingt (Peak " + juce::String (hornPeak, 3) + ")");

            // Speichern in die Datei
            const auto edited = live.getDraft().replace ("\"Mein Horn\"", "\"Mein Horn 2\"");
            check (live.compile (edited) && live.saveToCurrentFile() && horn.loadFileAsString() == edited, "Speichern schreibt in die Datei");

            // Preset mit eigenem Instrument: enthaelt Code, Dateiname und Reglerwerte
            live.setValue (0, live.getProgram()->params[0].min);
            auto& presetManager = processor.getPresetManager();
            const auto xml = presetManager.createXml ("Live-Test");
            const auto* liveXml = xml->getChildByName ("LiveCode");
            check (liveXml != nullptr && liveXml->getAllSubText() == edited && liveXml->getStringAttribute ("file") == "Mein Horn.dsp",
                   "Preset enthaelt Code und Dateiname des eigenen Instruments");

            live.loadFile (folder.getChildFile ("Zweite Floete.dsp"));
            setParam (state, pms::ids::model, 0.0f);
            presetManager.applyXml (*xml);
            check (juce::roundToInt (getParam (state, pms::ids::model)) == (int) types.size() && live.getRunningCode() == edited
                     && live.getCurrentFile() == horn && std::abs (live.getValue (0) - live.getProgram()->params[0].min) < 1.0e-4f,
                   "Preset laden stellt Live-Modell, Code, Datei und Regler wieder her");

            pms::LiveEngine::setUserInstrumentFolder ({});
            setParam (state, pms::ids::model, 0.0f);
            setParam (state, pms::ids::mpe, 1.0f);
            folder.getParentDirectory().deleteRecursively();
        }
        else
        {
            std::printf ("  [ -- ] uebersprungen: %s\n", pms::LiveEngine::getUnavailableReason().toRawUTF8());
        }

        // Blockdiagramm neben dem Faust-Code
        std::printf ("Blockdiagramm\n");

        if (pms::LiveEngine::isAvailable())
        {
            const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PhysModSynthTest-Diagramm");
            folder.deleteRecursively();
            juce::String error;

            const auto start = juce::Time::getMillisecondCounterHiRes();
            const auto top = pms::LiveEngine::createDiagrams (PhysModSynthProcessor::getModelSource ("Violin"), folder, error);
            const auto ms = juce::Time::getMillisecondCounterHiRes() - start;
            const auto pages = folder.findChildFiles (juce::File::findFiles, true, "*.svg").size();
            check (top.existsAsFile() && pages > 10,
                   "Violine: " + juce::String (pages) + " SVG-Seiten in " + juce::String (juce::roundToInt (ms)) + " ms " + error);

            pms::LiveEngine::createDiagrams ("process = undefiniert;", folder.getChildFile ("fehler"), error);
            check (error.isNotEmpty(), "fehlerhafter Code meldet: " + error.upToFirstOccurrenceOf ("\n", false, false));

            // Ansicht: Diagramm im Hintergrund erzeugen, anzeigen, Block oeffnen, zurueck
            pms::FaustDiagramView view;
            view.setSize (800, 600);
            view.setCode (PhysModSynthProcessor::getModelSource ("Violin"));

            for (int i = 0; i < 1000 && view.isBusy(); ++i)
                pumpMessages (10);

            check (view.getCurrentPage().getFileName() == "process.svg" && view.getNumLinks() > 0,
                   "Ansicht zeigt process.svg mit " + juce::String (view.getNumLinks()) + " anklickbaren Bloecken");

            const auto image = view.createComponentSnapshot (view.getLocalBounds());
            int coloured = 0;

            for (int y = 40; y < image.getHeight(); y += 4)
                for (int x = 0; x < image.getWidth(); x += 4)
                    coloured += image.getPixelAt (x, y).getBrightness() > 0.9f ? 1 : 0;

            check (coloured > 500, "Diagramm wird gezeichnet (" + juce::String (coloured) + " helle Punkte)");
            folder.deleteRecursively();
        }
        else
        {
            std::printf ("  [ -- ] uebersprungen: %s\n", pms::LiveEngine::getUnavailableReason().toRawUTF8());
        }

        std::printf ("Standardwerte\n");
        check (getParam (state, pms::ids::bendRange) > 47.5f, "MPE Bend Range = 48 Halbtoene (Osmose-Standard)");

        std::printf ("Zustand und Presets\n");
        auto& presets = processor.getPresetManager();
        check (presets.getPresets().size() >= 14, juce::String (presets.getPresets().size()) + " Presets gefunden");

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
