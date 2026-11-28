# PhysModSynth

Polyphoner Physical-Modeling-Synthesizer als VST3-Plugin (plus Standalone-Programm zum Entwickeln),
gebaut für MPE-Controller wie den Expressive E Osmose. Modelle in Faust, eigene Instrumente zur Laufzeit.
Lizenz: [AGPLv3](LICENSE).

![Screenshot](docs/screenshot.png)

| Baustein | Lösung |
|---|---|
| DSP | [Faust](https://faust.grame.fr) – jedes Modell ist eine `.dsp`-Datei in `dsp/` |
| Plugin / VST3 | [JUCE 9](https://juce.com) über CMake |
| UI | [foleys_gui_magic](https://github.com/ffAudio/foleys_gui_magic) (BSD-3): Layout als XML, im Debug-Build live editierbar; Drehknöpfe, Schieber, Oszilloskop, Spektrum, Pegelanzeige; dazu eine animierte Darstellung des Resonators |
| Spielweise | 16 Stimmen, MPE (Druck, Timbre, Pitch-Bend pro Note) oder klassisches MIDI |
| Presets | XML-Dateien, Werks-Presets einkompiliert, User-Presets im Benutzerordner |
| Entwicklung | VS Code mit CMake Tools, Tasks und Debug-Konfigurationen in `.vscode/` |

Enthalten sind sieben Resonatoren, jeder mit eigenen Reglern und eigener animierter Darstellung:

| Modell | Datei | Prinzip |
|---|---|---|
| **Saite** | `String.dsp` | Wellenleiter, gezupft oder gestrichen |
| **Klarinette** | `Tube.dsp` | zylindrisches Rohr mit Rohrblatt – nur ungerade Teiltöne |
| **Modal** | `Modal.dsp` | Stab/Glocke aus 8 Eigenmoden |
| **Flöte** | `Flute.dsp` | beidseitig offenes Rohr, angeblasen über einen Luftstrahl |
| **Saxophon** | `Sax.dsp` | konisches Rohr mit Rohrblatt – alle Teiltöne |
| **Violine** | `Violin.dsp` | gestrichene Saite: Bogen-Reibung in der Rückkopplung (nach Smith/STK), Vibrato mit verzögertem Einsatz |
| **Trompete** | `Brass.dsp` | Blechbläser, vereinfacht: Rohr mit allen Naturtönen, harte Lippen-Kennlinie, fester Formant um 1.2 kHz |

Bei Klarinette, Flöte, Saxophon und Trompete ist der Druck (MPE-Z bzw. Anschlagstärke/Aftertouch) der Atem,
bei der Violine die Bogengeschwindigkeit; ohne Druck bleiben sie still. Cello und Akustikgitarre gibt es als
Presets (Violine bzw. Saite mit passendem Korpus, siehe **Body-Faltung**).

Dazu kommen **eigene Instrumente**: `.dsp`-Dateien, die das Plugin zur Laufzeit übersetzt – ohne neu zu bauen
(siehe Abschnitt 4).

---

## 1. Voraussetzungen (Windows)

1. **Visual Studio Build Tools** (2022 oder neuer) mit dem Workload *Desktopentwicklung mit C++*
   – oder ein vollständiges Visual Studio. VS Code selbst bringt keinen Compiler mit.
2. **CMake ≥ 3.22** und **Git** (beide im `PATH`).
3. **VS Code** mit den Erweiterungen *C/C++* und *CMake Tools* (werden beim Öffnen vorgeschlagen).
4. **Faust** (optional, aber nötig sobald du `.dsp`-Dateien änderst):
   Installer von <https://faust.grame.fr/downloads/>, `faust.exe` muss im `PATH` liegen.
   Ohne Faust baut das Projekt mit den eingecheckten Dateien aus `dsp/generated/`.
   Für Syntax-Highlighting gibt es im VS-Code-Marketplace Faust-Erweiterungen.

JUCE und foleys_gui_magic lädt CMake beim ersten Konfigurieren selbst herunter
(nach `build/_deps`, einmalig ein paar Minuten).

## 2. Bauen und starten

Ordner in VS Code öffnen, Preset **Standard** wählen, dann:

- `Strg+Umschalt+B` → **Build: Debug**
- `F5` → **Standalone (Debug)** startet das Plugin als eigenes Programm mit Debugger

Oder im Terminal:

```powershell
cmake --preset default
cmake --build --preset debug      # oder: release
ctest --preset default            # Tests
```

Ergebnisse:

```
build/PhysModSynth_artefacts/<Debug|Release>/VST3/PhysModSynth.vst3
build/PhysModSynth_artefacts/<Debug|Release>/Standalone/PhysModSynth.exe
```

Der erste Build dauert einige Minuten (JUCE wird mitkompiliert), danach nur noch Sekunden.

### In Cubase verwenden

Nach jedem Build wird das VST3 nach `%LOCALAPPDATA%\Programs\Common\VST3` kopiert
(Benutzer-VST3-Ordner, keine Admin-Rechte nötig). Findet Cubase es dort nicht, den Pfad im
*VST-PlugIn-Manager* ergänzen oder das `.vst3` nach `C:\Program Files\Common Files\VST3` kopieren.
Abschalten lässt sich das Kopieren mit `-DPMS_COPY_PLUGIN_AFTER_BUILD=OFF`.

Für Cubase immer den **Release**-Build nehmen – der Debug-Build ist deutlich langsamer und
öffnet zusätzlich das Editor-Fenster des GUI-Designers.

### Osmose / MPE

- Im Plugin **MIDI Mode = MPE** (Standard) und **MPE Bend Range = 48** (Standard des Osmose).
- Das Plugin erwartet die rohen MPE-Daten: Kanal 1 = Master, Kanäle 2–16 = je eine Note.
  Die Spur muss also alle MIDI-Kanäle durchreichen (Kanal „Alle/Any“).
- Zuordnung: Tastendruck (Z) → `pressure`, Vor/Zurück (Y, CC 74) → `timbre`,
  seitliches Wackeln/Glide (X) → Tonhöhe, Anschlag → `gain`.
- Für den Motif XS oder andere Keyboards: **MIDI Mode = Classic MIDI**. Dann übernimmt die
  Anschlagstärke die Rolle des Drucks (sonst bliebe die Röhre stumm), Aftertouch kann ihn erhöhen,
  das Pitch-Rad arbeitet mit ±2 Halbtönen.

---

## 3. Aufbau

```
PhysModSynth/
├─ CMakeLists.txt            Projekt, Abhängigkeiten, Liste der Resonatoren
├─ CMakePresets.json
├─ cmake/Resonators.cmake    Faust → C++ und Erzeugung der Modell-Registry
├─ dsp/
│  ├─ voice.lib              Stimmen-Schnittstelle (freq, gain, gate, pressure, timbre) als Bibliothek;
│  │                         die Modelle definieren dieselben Regler direkt (läuft so auch in der Faust-IDE)
│  ├─ String.dsp  Tube.dsp  Modal.dsp  Flute.dsp  Sax.dsp  Violin.dsp  Brass.dsp
│  ├─ _Template.dsp.txt      Vorlage für neue Modelle
│  ├─ faust_arch.h           minimale Faust-Architekturdatei
│  └─ generated/             von Faust erzeugter C++-Code (eingecheckt)
├─ source/
│  ├─ dsp/Resonator.h        Schnittstelle „eine Stimme eines Modells“ – ohne JUCE, ohne Faust
│  ├─ dsp/FaustResonator.h   Adapter Faust-Klasse → Resonator, liest Parameter + Metadaten aus
│  ├─ synth/ResonatorVoice   MPE-Stimme: Note/Druck/Timbre/Bend → Resonator, Ausklang-Erkennung
│  ├─ synth/SynthEngine      16 Stimmen, MPE-/Legacy-Umschaltung, Master-Gain
│  ├─ synth/Effects          Chorus → Delay → Reverb → Pan auf der Summe der Stimmen
│  ├─ Parameters             alle Plugin-Parameter (global + automatisch je Modell)
│  ├─ live/LiveFaust         Live-Modell: Faust-Code zur Laufzeit übersetzen, Stimmen ohne Aussetzer tauschen
│  ├─ presets/PresetManager  Laden/Speichern/Löschen, Werks- und User-Presets
│  ├─ ui/PresetBar           Preset-Leiste
│  ├─ ui/ResonatorView       animierte Darstellung des gewählten Modells (Saiten, Rohr, Stab)
│  ├─ ui/ResonatorPanel      Drehknöpfe des gewählten Modells (automatisch erzeugt)
│  ├─ ui/FaustCodeView       Knopf „Faust Code“: Quelltext des gewählten Modells; Editor mit Compiler-Ausgabe für das Live-Modell
│  └─ PluginProcessor        verbindet alles, registriert die UI-Komponenten
├─ resources/
│  ├─ magic.xml              GUI-Layout und Farben
│  └─ presets/*.pmpreset     Werks-Presets
└─ tests/
   ├─ RenderTest.cpp         nur DSP: endlich, nicht stumm, Stimmung auf ±15 Cent
   └─ PluginTest.cpp         ganzes Plugin: MIDI/MPE → Audio, Presets, DAW-Zustand
```

`PluginTest --snapshots <Ordner>` speichert statt der Tests je Resonator ein Bild des GUIs
(so ist `docs/screenshot.png` entstanden).

Signalfluss:

```
MIDI/MPE ─► juce::MPESynthesiser ─► 16 × ResonatorVoice ─► Σ ─► Effekte ─► Master-Gain ─► Ausgang
                                        │  (Spread)          (Chorus, Delay,        │
                 Parameter (APVTS) ─────┘                     Reverb, Pan)   Oszilloskop / Spektrum / Meter
```

Die Effekte arbeiten auf der Summe aller Stimmen; steht ein Mix-Regler auf 0, wird der Effekt
übersprungen. **Spread** verteilt die Stimmen nach Tonhöhe im Stereobild (tief links, hoch rechts),
**Pan** verschiebt das Ganze. Alle Effekt-Parameter landen in den Presets.

**Body-Faltung** (erster Effekt der Kette, `synth/Body`): Der Klang wird mit der Impulsantwort eines
Instrumentenkorpus gefaltet – erst dadurch klingt eine gestrichene Saite nach Geige. Zur Wahl stehen
*Violine*, *Cello* und *Gitarre* (synthetisch erzeugt aus typischen Korpus-Resonanzen; die Frequenzen
sind Näherungen, nicht gemessen) oder eine eigene **WAV-Datei** (Knopf *WAV…*, auch AIFF/FLAC, höchstens
4 s). Jede Impulsantwort wird so normalisiert, dass ein typisches Instrumentenspektrum (rosa) gleich laut
bleibt. Der Dateipfad steht im Preset und im DAW-Projekt. Bei fremden Aufnahmen die Lizenz prüfen.

Jede Stimme hält von **jedem** Modell eine fertig initialisierte Instanz. Das gewählte Modell wird
beim Anschlag festgelegt; ein Wechsel braucht deshalb keine Speicherallokation im Audio-Thread,
und bereits klingende Noten klingen mit ihrem alten Modell aus.

---

## 4. Einen neuen Resonator hinzufügen

1. `dsp/_Template.dsp.txt` nach `dsp/Brass.dsp` kopieren und das Modell schreiben.
2. In `CMakeLists.txt` den Namen **hinten** anhängen – an beiden Stellen:

   ```cmake
   pms_add_resonators(PhysModSynth  String Tube Modal Flute Sax Brass)
   ...
   pms_add_resonators(ResonatorTest String Tube Modal Flute Sax Brass)
   ```
3. Bauen. Fertig: Das Modell steht in der Auswahl, seine Regler sind automatisierbare
   Plugin-Parameter (`Brass_<regler>`), haben Drehknöpfe im UI und landen in den Presets.
   Der Test prüft das neue Modell automatisch mit.

Regeln für `.dsp`-Dateien:

- Die fünf Regler der Stimmen-Schnittstelle (Block `v = environment { … }` am Dateianfang, identisch zu
  `voice.lib`) setzt der C++-Code pro Stimme; **alle anderen** `hslider`/`nentry`
  werden Plugin-Parameter. Metadaten: `[unit:s]`, `[scale:log]`, `[tooltip:…]`.
- Ein Ausgang = mono, zwei = stereo. Keine Eingänge.
- `declare visual "…";` wählt die animierte Darstellung: `string`, `bowed`, `clarinet`, `flute`, `sax`, `brass` oder `modal`.
  Ohne Angabe erscheint eine schlichte Welle. Neue Bilder kommen in `source/ui/ResonatorView.cpp` dazu.
- Das Modell muss von selbst ausklingen, wenn `gate` = 0 und `pressure` = 0 – die Stimme wird
  freigegeben, sobald sie 50 ms lang unter −80 dB liegt.
- Vorsicht mit `si.smoo` auf Werten, die beim Anschlag sofort stimmen müssen (siehe Vorlage).
- Wird ein Modell instabil (NaN oder Pegel > +24 dB), schaltet die Stimme es stumm und setzt es zurück.
- Reihenfolge nie umsortieren: Die Position ist der Wert des Host-Parameters „Resonator“
  (DAW-Automation). Presets sind davon unabhängig, sie speichern die Modell-ID.

Ein Modell muss nicht in Faust geschrieben sein: Wer `pms::Resonator` direkt in C++ implementiert
und in die Registry einträgt, bekommt dieselbe Integration.

Nützlich beim Entwickeln: Task **Faust: Blockdiagramm (SVG)** und die
[Faust-Bibliotheksdoku](https://faustlibraries.grame.fr) (`physmodels.lib` enthält Bausteine für
Saiten, Rohre, Blätter, Membranen).


### Eigene Instrumente – ohne neu zu bauen

Jede `.dsp`-Datei im Ordner **`%APPDATA%\PhysModSynth\Instruments`** ist ein spielbares Instrument.
Wähle in der Resonator-Auswahl **Live (Faust)**; darunter erscheint eine zweite Auswahl mit allen Dateien
dieses Ordners.

- **Hinzufügen…** kopiert eine `.dsp`-Datei von irgendwo in den Ordner und lädt sie.
- **Ordner** öffnet ihn im Explorer. Dort abgelegte Dateien erscheinen nach spätestens zwei Sekunden.
- Im Fenster **Faust Code** bearbeiten, **Speichern** (Strg+S) schreibt zurück in die Datei,
  **Speichern als…** schlägt den Ordner vor.
- Die Datei muss die Regeln oben einhalten (die fünf Stimmen-Regler, keine Eingänge). Am einfachsten
  beginnst du mit **Vorlage…** im Code-Fenster oder mit einer Kopie aus `dsp/`.
- Ein Preset mit eigenem Instrument enthält dessen **Code** (plus Dateiname und Reglerwerte) – es
  funktioniert also auch auf einem Rechner, auf dem die Datei fehlt.
- Einschränkung wie beim Live-Modell: Die Regler sind keine Host-Parameter (nicht automatisierbar).
  Für ein festes, automatisierbares Modell die Datei nach `dsp/` kopieren und wie oben eintragen.

### Live-Modell: Faust-Code im laufenden Plugin bearbeiten

Der letzte Eintrag der Resonator-Auswahl, **Live (Faust)**, ist ein Modell, dessen Code du im
Fenster **Faust Code** bearbeitest. Es wird etwa eine halbe Sekunde nach dem letzten Tastendruck
neu übersetzt (libfaust mit LLVM, gleich schnell wie die festen Modelle) und klingt sofort –
mit Osmose, 16 Stimmen, Effekten und Grafik.

- **Ausgabe des Compilers** steht unter dem Editor: grün bei Erfolg, rot mit Fehlermeldung.
  Der Knopf **Zeile N** springt zur bemängelten Zeile.
- **Fehlerhafter Code ersetzt nie den Klang**: Es läuft die letzte Version weiter, die sich
  übersetzen liess. **Zurück** holt Schritt für Schritt frühere Versionen in den Editor
  (bis zu 50, solange das Plugin läuft).
- Die festen Modelle werden vom Live-Modell nie verändert. **Im Live-Modell bearbeiten**
  (bei einem festen Modell) kopiert dessen Code und Reglerstellungen als Ausgangspunkt,
  **Vorlage…** lädt den Code eines festen Modells in den Editor.
- **Speichern als…** schreibt eine `.dsp`-Datei. Liegt sie in `dsp/` und steht ihr Name in
  `CMakeLists.txt`, wird daraus beim nächsten Build ein festes Modell (siehe oben).
- Code und Reglerwerte des Live-Modells werden im DAW-Projekt gespeichert, aber nicht in Presets.
- Die Regler des Live-Modells sind **keine Host-Parameter** (ein VST3 legt seine Parameterliste
  beim Laden fest) und lassen sich deshalb nicht automatisieren. Dafür ist der Schritt zum
  festen Modell da.

Voraussetzung ist eine Faust-Installation beim Bauen (CMake meldet
`Live-Modell (Faust zur Laufzeit): ON`). `faust.dll` wird erst geladen, wenn das Live-Modell
zum ersten Mal gewählt wird – gesucht wird sie neben dem Plugin und in der Faust-Installation.
Fehlt sie, läuft das Plugin normal weiter, nur das Live-Modell meldet „nicht verfügbar“.
Abschalten: `-DPMS_FAUST_LIVE=OFF`.

Grenzen: Code, der sich übersetzen lässt, aber instabil ist, wird wie bei den festen Modellen
pro Stimme stummgeschaltet (NaN oder Pegel > +24 dB). Gegen Code, der beim Übersetzen sehr
lange braucht oder riesige Verzögerungsleitungen anlegt, gibt es keinen Schutz.

---

### MIDI-Controller zuordnen (MIDI Learn)

Jeder Drehknopf im Fenster lässt sich mit einem MIDI-Controller (CC) bedienen:

1. Am Controller einen Regler bewegen (dabei keine Taste spielen). Das Feld **MIDI Learn**
   oben rechts zeigt seine Nummer, z. B. „CC 21 ziehen“.
2. Das Feld mit der Maus auf den gewünschten Drehknopf ziehen und loslassen.

Ein Klick auf das Feld zeigt alle Zuordnungen und entfernt sie einzeln oder gesamt. Pro Knopf
gilt ein Controller; eine neue Zuordnung ersetzt die alte. Das funktioniert für die Regler der
festen Modelle, die Effekte, den Gain und auch für die Regler des Live-Modells (dort bleibt die
Zuordnung über das Neu-Übersetzen erhalten, solange der Regler seinen Namen behält).

- Die Zuordnungen werden im DAW-Projekt bzw. in den Standalone-Einstellungen gespeichert.
- Der MIDI-Kanal spielt keine Rolle. **CC 74** ist im MPE-Betrieb die Vor/Zurück-Bewegung der
  Taste (Timbre) und deshalb gesperrt; CC 120–127 sind Kanal-Befehle.
- Mehrere Instanzen des Plugins im selben Host teilen sich die Zuordnungen (Eigenheit von
  foleys_gui_magic).

---

## 5. Oberfläche anpassen

Das komplette Layout steht in `resources/magic.xml`. Im **Debug**-Build öffnet sich neben dem
Plugin die *Toolbox* von foleys_gui_magic: Elemente per Drag & Drop anordnen, Eigenschaften und
Farben ändern, mit *File → Save* zurück nach `magic.xml` schreiben, neu bauen.

Verfügbare Elemente: `View` (Flexbox-Container), `Slider` (rotary, linear, …), `ComboBox`,
`ToggleButton`, `TextButton`, `Label`, `Plot`, `Meter`, `XYDragComponent`, `KeyboardComponent`,
`MidiLearn` sowie die eigenen: `PresetBar`, `MidiLearnBox`, `LanguageBox`, `BodyFileButton`, `ResonatorView`,
`ResonatorPanel` und `FaustCodeButton`.

**Sprache:** Die Oberfläche gibt es auf Englisch und Deutsch (Auswahl oben rechts: *Auto* folgt
Windows). Texte stehen im Code englisch in `TRANS ("…")`, die deutsche Fassung in
`resources/lang/de.txt`. Eine weitere Sprache: Datei nach demselben Muster anlegen und in
`source/Language.cpp` einhängen. Der PluginTest meldet Texte ohne Übersetzung.

- Globale Parameter bindest du mit `parameter="…"` an ein Element.
- Datenquellen für Plots sind `waveform`, `spectrum` (beide `Plot`) und `output` (`Meter`).
- Eigene Komponenten: Klasse von `foleys::GuiItem` ableiten und in
  `PhysModSynthProcessor::initialiseBuilder()` registrieren – `ui/PresetBar` ist das Muster dafür.

Bekannte Eigenheit: Ein `ToggleButton` von foleys_gui_magic zeigt bei Bool-Parametern mit
Standardwert „an“ anfangs den falschen Zustand. Der MIDI-Modus ist deshalb ein Auswahl-Parameter.

---

## 6. Presets

- **Werks-Presets**: `resources/presets/*.pmpreset`, werden ins Plugin einkompiliert.
  Ein gutes User-Preset wird zum Werks-Preset, indem du die Datei dorthin kopierst.
- **User-Presets**: `%APPDATA%\PhysModSynth\Presets\*.pmpreset` (Knopf *Save* in der Preset-Leiste).

Das Format ist lesbares XML mit echten Werten:

```xml
<PhysModPreset name="Bowed Drone" version="1" model="String">
  <Param id="masterGain" value="-4"/>
  <Param id="String_bow" value="0.9"/>
  ...
</PhysModPreset>
```

Fehlende Parameter erhalten beim Laden ihren Standardwert, unbekannte werden ignoriert – alte
Presets bleiben also gültig, wenn Modelle oder Regler dazukommen. **MIDI Mode** und
**MPE Bend Range** gehören zum Controller-Setup und werden von Presets nicht angefasst
(im DAW-Projekt werden sie gespeichert).

---

## 7. Lizenzen

**PhysModSynth** steht unter der **GNU Affero General Public License v3** (siehe [LICENSE](LICENSE)).
Du darfst es benutzen, verändern und weitergeben; wer eine veränderte Fassung weitergibt (auch als
fertiges Plugin), muss deren Quellcode unter derselben Lizenz zugänglich machen.

Verwendete Bausteine:

- **JUCE 9**: AGPLv3 oder kommerzielle JUCE-Lizenz. PhysModSynth nutzt die AGPLv3 – deshalb steht
  auch das Projekt unter dieser Lizenz. Wer das Plugin geschlossen weitergeben will, braucht eine
  kommerzielle JUCE-Lizenz (<https://juce.com/get-juce>).
- **foleys_gui_magic**: BSD-3-Clause.
- **Faust**: Die Faust-Bibliotheken (`stdfaust.lib` usw.) haben eigene, im Kopf jeder Funktion
  genannte Lizenzen; sie werden beim Übersetzen in `dsp/generated/` eingebaut. Das Live-Modell
  lädt `faust.dll` aus einer installierten Faust-Distribution; sie wird nicht mitgeliefert.
- Die eingebauten Korpus-Impulsantworten sind synthetisch erzeugt (keine fremden Aufnahmen).

Hinweis: `PLUGIN_MANUFACTURER_CODE` und `PLUGIN_CODE` in `CMakeLists.txt` nach einer
Veröffentlichung nicht mehr ändern – Hosts erkennen das Plugin daran.
