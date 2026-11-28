#pragma once

#include "dsp/Resonator.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>

/*  Live-Modell: Faust-Code, der im laufenden Plugin uebersetzt wird (libfaust + LLVM).

    Grundsaetze:
      - Die fest eingebauten Modelle werden nie angefasst. Das Live-Modell ist ein
        zusaetzlicher Eintrag in der Resonator-Auswahl.
      - Fehlerhafter Code ersetzt NIE das klingende Modell: es laeuft immer die letzte
        Version weiter, die sich uebersetzen liess. Die Fehlermeldung des Compilers
        steht in getMessages().
      - Jede erfolgreich uebersetzte Version landet in einer Liste; mit
        revertToPrevious() geht es Schritt fuer Schritt zurueck.
      - Uebersetzt wird im Message-Thread. Der Audio-Thread uebernimmt den fertigen Satz
        Stimmen am Blockanfang durch einen Zeigertausch (kein Lock, keine Allokation).

    Die Bibliothek faust.dll wird erst beim ersten Gebrauch geladen. Fehlt sie, bleibt
    das Plugin voll funktionsfaehig, nur das Live-Modell meldet "nicht verfuegbar".
*/
namespace pms
{

/** Ein uebersetztes Faust-Programm. Erzeugt Stimmen; lebt, solange Stimmen davon existieren. */
class LiveProgram
{
public:
    ~LiveProgram();

    /** Uebersetzt den Code. Bei einem Fehler: nullptr und die Meldung des Compilers in `error`. */
    static std::shared_ptr<const LiveProgram> compile (const juce::String& code, juce::String& error);

    std::unique_ptr<Resonator> createVoice() const;

    juce::String code;
    std::string name, description, visual;
    std::vector<ResonatorParam> params;        // ohne die fuenf Regler der Stimmen-Schnittstelle
    int numOutputs = 1;

private:
    LiveProgram() = default;
    void* factory = nullptr;                   // llvm_dsp_factory
};

/** Ein Satz fertig vorbereiteter Stimmen eines Programms samt aktueller Reglerwerte. */
struct LiveVoiceSet
{
    std::shared_ptr<const LiveProgram> program;
    std::vector<std::unique_ptr<Resonator>> voices;
    std::vector<std::atomic<float>> values;    // Reihenfolge wie program->params
    double sampleRate = 0.0;
};

class LiveEngine final : public juce::ChangeBroadcaster,
                         private juce::Timer,
                         private juce::AsyncUpdater
{
public:
    /** ID bzw. Anzeigename des Live-Modells in Auswahl und Presets. */
    static constexpr const char* modelId = "Live";
    static constexpr const char* modelName = "Live (Faust)";

    explicit LiveEngine (int numVoices);
    ~LiveEngine() override;

    /** Ist libfaust geladen? Sonst nennt getUnavailableReason() den Grund. */
    static bool isAvailable();

    //==========================================================================
    // Eigene Instrumente: .dsp-Dateien im Benutzerordner, ohne neu zu bauen spielbar.
    // Windows: %APPDATA%\PhysModSynth\Instruments

    static juce::File getUserInstrumentFolder();
    static void setUserInstrumentFolder (const juce::File& folder);     // nur fuer Tests
    static juce::Array<juce::File> getUserInstruments();                // alphabetisch
    static juce::File findUserInstrument (const juce::String& fileName); // leer, wenn nicht vorhanden

    /** Laedt eine .dsp-Datei als klingendes Modell (Regler auf ihre Standardwerte). */
    bool loadFile (const juce::File& file);

    /** Die Datei, aus der der Code stammt bzw. in die "Speichern" schreibt (leer = nicht gespeichert). */
    juce::File getCurrentFile() const;
    void setCurrentFile (const juce::File& file);

    /** Schreibt den Entwurf in die aktuelle Datei. */
    bool saveToCurrentFile();
    static juce::String getUnavailableReason();

    /** Blockdiagramme wie "faust -svg": schreibt die SVG-Dateien nach `folder` und liefert
        die oberste Ebene (process.svg). Bei einem Fehler: leere Datei und Meldung in `error`.
        Aus jedem Thread aufrufbar (libfaust ist durch einen Lock geschuetzt). */
    static juce::File createDiagrams (const juce::String& code, const juce::File& folder, juce::String& error);

    //==========================================================================
    // Message-Thread

    /** Uebersetzt den Code und macht ihn bei Erfolg zum klingenden Modell.
        Bei einem Fehler bleibt das bisherige Modell unveraendert in Betrieb. */
    bool compile (const juce::String& code);

    /** Beim naechsten compile() die Regler auf die Standardwerte des neuen Codes setzen,
        statt gleichnamige Regler zu uebernehmen (z.B. wenn eine Vorlage geladen wird). */
    void useDefaultValuesOnNextCompile()        { discardOldValues = true; }

    /** Uebersetzt den Entwurf, falls noch kein Modell laeuft oder ein wiederhergestellter
        Entwurf (restoreDraft) noch nicht uebersetzt wurde. */
    void ensureRunning();

    /** Aus jedem Thread aufrufbar (Laden des Plugin-Zustands): merkt den Code als Entwurf vor.
        Uebersetzt wird er erst bei Bedarf - ensureRunning() bzw. ensureRunningLater(). */
    void restoreDraft (const juce::String& code);
    void ensureRunningLater()                   { triggerAsyncUpdate(); }

    /** Der Text im Editor - muss nicht uebersetzbar sein. */
    juce::String getDraft() const;
    void setDraft (const juce::String& code);

    /** Der Code des klingenden Modells (leer, solange keins laeuft). */
    juce::String getRunningCode() const;
    bool isDraftRunning() const                 { return getDraft() == getRunningCode(); }

    /** Ausgabe des letzten Uebersetzens: Fehlermeldung des Compilers oder Erfolgsmeldung. */
    juce::String getMessages() const;
    bool lastCompileSucceeded() const           { return lastOk; }

    /** Zurueck zur vorherigen Version, die sich uebersetzen liess. */
    bool canRevert() const                      { return history.size() > 1; }
    bool revertToPrevious();
    int getNumVersions() const                  { return history.size(); }

    /** Das klingende Programm (nullptr, solange keins laeuft) und seine Reglerwerte. */
    const LiveProgram* getProgram() const       { return uiSet != nullptr ? uiSet->program.get() : nullptr; }
    float getValue (int paramIndex) const;
    void setValue (int paramIndex, float value);

    /** Reglerwerte als Text "id=wert;id=wert" (fuer den Plugin-Zustand). */
    juce::String getValuesAsString() const;
    void setValuesFromString (const juce::String& text);

    /** MIDI-Controller fuer Regler des Live-Modells: Paare (CC, Regler-ID). Die Zuordnung
        gilt ueber das Neu-Uebersetzen hinweg, solange es einen Regler mit dieser ID gibt. */
    void setControllerMap (std::vector<std::pair<int, std::string>> map);

    //==========================================================================
    // Audio-Thread

    void prepare (double sampleRate);

    /** Am Blockanfang aufrufen: uebernimmt einen neu uebersetzten Satz Stimmen, falls einer
        bereitsteht, und liefert den aktuellen (oder nullptr). */
    LiveVoiceSet* beginBlock();

    /** Controller-Wert 0..1 auf den zugeordneten Regler des klingenden Live-Modells legen. */
    void handleController (int cc, float value01);

private:
    void timerCallback() override               { collectRetired(); }
    void handleAsyncUpdate() override            { ensureRunning(); }
    void collectRetired();
    void setMessages (const juce::String& text, bool ok);

    const int numVoices;
    std::atomic<double> sampleRate { 48000.0 };

    // Uebergabe an den Audio-Thread
    std::atomic<LiveVoiceSet*> pending { nullptr };    // neu, wartet auf Uebernahme
    std::atomic<LiveVoiceSet*> retired { nullptr };    // ausgemustert, wartet aufs Loeschen
    LiveVoiceSet* audioSet = nullptr;                  // gehoert dem Audio-Thread
    LiveVoiceSet* uiSet = nullptr;                     // der neueste Satz (Reglerwerte schreibt das GUI hier)

    juce::CriticalSection textLock;
    juce::String draft, runningCode, messages;
    juce::File currentFile;
    std::atomic<bool> draftNeedsCompile { false };
    bool discardOldValues = false;

    juce::SpinLock controllerLock;
    std::vector<std::pair<int, std::string>> controllerMap;
    std::atomic<bool> hasControllerMap { false };
    bool lastOk = true;
    juce::StringArray history;                         // erfolgreich uebersetzte Versionen, neueste zuletzt
    juce::StringPairArray restoredValues;              // aus dem Plugin-Zustand, bis zum naechsten Uebersetzen

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LiveEngine)
};

} // namespace pms
