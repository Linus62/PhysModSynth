# PhysModSynth – Projektnotizen für Claude Code

Sprache: Deutsch, Anrede „du“. Entwickler: Linus (arbeitet sonst in C#/.NET, C++ nur gelegentlich, VS Code neu).

## Worum es geht

Eigener polyphoner Physical-Modeling-Synthesizer als VST3-Plugin (plus Standalone zum Entwickeln).
Gespielt wird er mit einem Expressive E Osmose CE 61 (MPE) in Cubase 15; zusätzlich Yamaha Motif XS8
(klassisches MIDI). Entwicklungsrechner: Windows 11, VS Code, Visual Studio Build Tools (C++), CMake, Git.

Bausteine: Faust (DSP, eine `.dsp`-Datei pro Resonator), JUCE 9.0.5 (Plugin, VST3), foleys_gui_magic
(UI per XML, BSD-3), Presets als XML.

## Bauen und testen (Windows)

Windows PowerShell 5.1 kennt kein `&&` – deshalb stehen Konfigurieren und Bauen in getrennten VS-Code-Tasks.

```powershell
cmake --preset default
cmake --build --preset debug      # oder: release
ctest --preset default
```

- Debug: öffnet zusätzlich den GUI-Editor („Toolbox“) von foleys_gui_magic. Für Cubase immer **Release** bauen.
- Das VST3 wird nach `%LOCALAPPDATA%\Programs\Common\VST3` kopiert (abschaltbar: `-DPMS_COPY_PLUGIN_AFTER_BUILD=OFF`).
- Faust 2.88 ist installiert (`C:\Program Files\Faust`, nicht im `PATH`, CMake findet es dort). Geänderte `.dsp`-Dateien werden beim Bauen übersetzt. `dsp/generated/` ist eingecheckt, damit das Projekt auch ohne Faust baut.
- Mit Faust-Installation baut CMake das Live-Modell ein (libfaust/LLVM, `faust.dll` wird verzögert geladen; abschaltbar mit `-DPMS_FAUST_LIVE=OFF`).
- Tests: `RenderTest` (nur DSP: endlich, nicht stumm, Stimmung ±15 Cent, Pegel der ersten Teiltöne) und `PluginTest` (ganzes Plugin: MIDI/MPE → Audio, Effekte, Body-Faltung, Live-Modell, eigene Instrumente, MIDI Learn, Presets, DAW-Zustand). Beide laufen unter Windows/MSVC grün.
- `PluginTest --snapshots <Ordner>` speichert Bilder des GUIs je Modell (keine Tests) – so lässt sich die Oberfläche ohne Bildschirm prüfen.
- Die Standalone-EXE lässt sich nicht neu linken, solange sie läuft (LNK1168) – dann den Nutzer bitten, sie zu schliessen.
- Debug-Build: Der GUI-Editor legt alle 10 s `resources/magic.sav*.xml` an (Sicherungskopien, stehen in `.gitignore`).

## Aufbau (Kurzfassung)

- Modelle in `dsp/`: String (Saite), Tube (Klarinette), Modal, Flute, Sax, Violin, Brass (Trompete, vereinfacht).
- Stimmen-Schnittstelle `freq`, `gain`, `gate`, `pressure` (MPE-Z), `timbre` (MPE-Y): steht als `v = environment { … }` direkt in jeder `.dsp` (damit sie unverändert in der Faust-IDE läuft); `dsp/voice.lib` ist die gleichwertige Bibliothek. Alle **anderen** Regler einer `.dsp` werden automatisch Plugin-Parameter und Drehknöpfe. `declare visual "…"` wählt die Grafik.
- `source/dsp/Resonator.h`: Schnittstelle „eine Stimme eines Modells“ (ohne JUCE/Faust). `FaustResonator.h` ist der Adapter.
- `source/synth/`: MPE-Stimme und Engine (16 Stimmen, MPE/klassisch umschaltbar), `Effects` (Body-Faltung → Chorus → Delay → Reverb → Pan), `Body` (Korpus-Faltung, eingebaute synthetische Impulsantworten oder WAV).
- `source/live/LiveFaust.*`: Live-Modell = letzter Eintrag der Resonator-Auswahl (ID `Live`); Faust-Code zur Laufzeit übersetzt, fehlerhafter Code ersetzt nie den Klang, Versionen für „Zurück“. Eigene Instrumente: `.dsp`-Dateien in `%APPDATA%\PhysModSynth\Instruments`.
- `source/ui/`: `ResonatorView` (animierte Grafik), `ResonatorPanel` (Knöpfe, beim Live-Modell auch Auswahl eigener Instrumente), `FaustCodeView` (Code-Fenster/Editor), `FaustDiagramView` (Blockdiagramm neben dem Code: libfaust `-svg` im Hintergrund-Thread, Cache in `%TEMP%\PhysModSynth-Diagramme`, Klick auf Block öffnet Unterdiagramm), `MidiLearn` (zeigt auch, wenn statt CC z. B. Pitchbend ankommt), `BodyFileButton`, `PresetBar`.
- `source/Parameters.*`, `source/presets/PresetManager.*` (Hooks `onCreateXml`/`onApplyXml` für Zustand außerhalb der Parameter: Korpus-Datei, Live-Code), `resources/magic.xml` (Layout), `resources/presets/*.pmpreset` (Werks-Presets).
- `cmake/Resonators.cmake`: Faust → C++ und Erzeugung der Modell-Registry.

## Regeln

- **Zweisprachige Oberfläche:** Sichtbare Texte im Code auf **Englisch** in `TRANS ("…")` (immer ein einzelnes String-Literal, Zahlen/Pfade per `%1` + `.replace` oder angehängt), deutsche Übersetzung in `resources/lang/de.txt` (mit echten Umlauten). Modellnamen, Beschreibungen und Tooltips in den `.dsp`-Dateien ebenfalls englisch, Deutsch in `de.txt`. Der PluginTest meldet fehlende und veraltete Einträge. Parameternamen (Host) bleiben englisch; Auswahl-Texte (Modelle, Korpus, MIDI-Modus) werden beim Laden des Plugins übersetzt. Sprachwahl: `source/Language.*`, Knopf `ui/LanguageBox`, Einstellung in `%APPDATA%\PhysModSynth\Settings.xml`. Code-Kommentare bleiben deutsch.

- Neuen Resonator: `dsp/_Template.dsp.txt` nach `dsp/<Name>.dsp` kopieren, Namen in `CMakeLists.txt` bei `pms_add_resonators(...)` **hinten** anhängen (beim Plugin **und** beim `ResonatorTest`). Reihenfolge nie ändern (Position = Wert des Host-Parameters).
- Kein `si.smoo` auf Werten, die beim Anschlag sofort stimmen müssen (Ausklingzeit, Rückkopplung): der Glätter startet bei 0.
- Ein Modell muss bei `gate = 0` und `pressure = 0` von selbst ausklingen.
- Presets speichern echte Werte und die Modell-ID. „MIDI Mode“ und „MPE Bend Range“ gehören zum Controller-Setup und werden nicht in Presets geschrieben.
- Osmose: MIDI Mode = MPE, MPE Bend Range = 48 Halbtöne (Standard). Ohne MPE ersetzt die Anschlagstärke den Druck.

## Umgesetzt (Stand November 2026)

- Flöte, Saxophon, Violine, Trompete; Effekte (Chorus, Delay, Reverb, Pan, Spread); Body-Faltung; animierte Grafik pro Modell; Code-Fenster mit Live-Modell; eigene Instrumente aus dem Benutzerordner; MIDI Learn für alle Knöpfe.
- **Violin.dsp**: eigener Streich-Wellenleiter nach Smith/STK (Bogen-Kennlinie in der Rückkopplung, zwei Saitenabschnitte), nicht `pm.violinModel`. Zuordnung anders als ursprünglich geplant: **Bogengeschwindigkeit ← `pressure`** (ohne Druck still, wie die Blasinstrumente), Bogenposition ← Regler + `timbre`, Andruck = Regler „Bow Force“. Vibrato mit `no.lfnoise`-Drift und verzögertem Einsatz, Haarrauschen. Noch offen: Hineinrutschen in die Tonhöhe, Zufallsabweichungen pro Note, Vergleich mit Referenzaufnahmen.
- **Ansicht pro Resonator**: umgesetzt ohne Faust-Bargraphs – `ResonatorView` rechnet die Bewegung aus Stimmenzustand (Pegel, Tonhöhe, Druck) und Reglern.
- **Body-Faltung**: eingebaute Korpusse (Violine, Cello, Gitarre) sind **synthetisch** aus Moden-Frequenzen aus dem Gedächtnis erzeugt, nicht gemessen. Normalisierung auf gleiche Lautheit für rosa Rauschen (JUCEs `Normalise::yes` senkt um 18 dB ab und normiert auf weißes Rauschen – zu leise und uneinheitlich).

## Geplant / Ideen

1. Gemessene Korpus-Impulsantworten (frei lizenziert) statt der synthetischen.
2. Violine verfeinern (siehe oben); Saite mit Dispersion; Haft-Gleit-Reibung beim Streichen.
3. Modulationsmatrix.
4. Echtes Lippenmodell für die Trompete.

## Was wir geprüft haben (damit es nicht nochmal geprüft wird)

- **`ir2dsp.py`** (Faust-Werkzeug von Grumiaux/Michon et al., ca. 2014) erzeugt aus einer Impulsantwort ein **modales Modell** (Frequenzen, Amplituden, Ausklingzeiten), keine Faltung. Aufruf laut altem Mailinglisten-Beitrag: `python ir2dsp.py in.wav out.dsp <Schwellwerte>`, braucht matplotlib und peakutils. In der Faust-Installation (2.70.3, apt) war es nicht enthalten; ob es heute noch sauber läuft, ist ungeprüft. Eine in einer KI-Antwort genannte „Faltungslänge 512“ gehört nicht dazu.
- **Streichermodell aus einer Google-KI-Antwort**: kompiliert nicht (`bodySim` mit `+` zwischen Blöcken ergibt 3 Eingänge). Nach Korrektur dieser Zeile schwingt es nicht: Pegel 0,005–0,03, fällt trotz `gate = 1` auf nahezu 0, keine stabile Tonhöhe. Ursache: Bogenkennlinie nicht in der Rückkopplung der Saite, zwei Saiten in Reihe, Schleifenverzögerung nicht kompensiert. Brauchbar bleiben nur die Einzelideen (Vibrato mit Drift, Rauschen, Korpus-Resonanzen um ca. 280/460/1100 Hz – aus dem Gedächtnis, ungeprüft).
- **STK-Lippenmodell für die Trompete** (Lippen als Resonanzfilter `fi.tf2`, Rohr = zwei Perioden, Atem quadriert und begrenzt): ließ sich nicht stimmen – je nach Lippen-Verstärkung, Güte, Reflexion und Frequenzverhältnis 30–170 Cent daneben, im Bass gar keine Schwingung (Lippenfilter übersteuert, die Lippen bleiben offen). `Brass.dsp` nutzt deshalb die Rohrstruktur des Saxophons mit Lippen-Kennlinie und festem Formant.
- **M-VAVE SMC-Mixer** (USB-Controller): im DAW-Modus (Mackie Control) senden die Fader Pitchbend pro Kanal, kein CC – MIDI Learn kann das nicht lernen (und in MPE wäre Pitchbend auf Kanal 2–16 ein Noten-Bend). Lösung: CC-Modus des Geräts (laut Omnisphere-Anleitung SHIFT + [ > ]; CC-Nummern mit der M-VAVE-Software „MidiSuite“ änderbar). Ist er in Cubase als Mackie Control/MIDI Remote eingerichtet, erreicht er die Instrumentenspur nicht.
- **Nagi** (Faust-basierter Plugin-Builder, Handbuch gelesen): Windows-Export VST3/CLAP, Instrumente mit nur `freq`/`gain`/`gate` (bis 16 Noten), **kein MPE** dokumentiert; braucht Faust, Rust und Visual Studio Build Tools (Administratorrechte). Eigenes HTML/JS-Widget („Custom“) möglich. Gut zum Ausprobieren von Modellen, kein Ersatz für dieses Projekt. Faust-IDE im Browser und `faust -svg` zeigen Blockdiagramme, aber nur statisch.

## Lizenz-Hinweise

Das Projekt steht unter **AGPLv3** (`LICENSE`, wegen JUCE 9: AGPLv3 oder kommerzielle Lizenz). Repo öffentlich geplant: keine privaten Daten (E-Mail, Pfade mit Benutzernamen) einchecken; Commits mit der GitHub-noreply-Adresse. foleys_gui_magic: BSD-3. Vor einer Veröffentlichung in `CMakeLists.txt` anpassen: `COMPANY_NAME`, `BUNDLE_ID`, `PLUGIN_MANUFACTURER_CODE`, `PLUGIN_CODE`.
