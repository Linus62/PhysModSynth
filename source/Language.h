#pragma once

#include <juce_core/juce_core.h>

/*  Sprache der Oberflaeche (Englisch / Deutsch).

    Alle sichtbaren Texte stehen im Code auf Englisch und laufen durch TRANS (...).
    Die deutschen Uebersetzungen stehen in resources/lang/de.txt (JUCE-Format
    "english" = "deutsch", einkompiliert). Neue Texte: im Code TRANS mit einem Text schreiben und
    die Zeile in de.txt ergaenzen - der PluginTest meldet fehlende Uebersetzungen.

    Die Wahl gilt pro Benutzer (nicht pro Preset oder Projekt) und steht in
    %APPDATA%\PhysModSynth\Settings.xml. "Automatisch" folgt der Sprache von Windows.

    Regeln fuer TRANS: immer EIN String-Literal (nicht "a" "b" zusammengesetzt), damit der
    Test es findet; veraenderliche Teile (Zahlen, Dateinamen) ausserhalb anhaengen. */
namespace pms::lang
{

enum class Choice { automatic = 0, english, german };

/** Gespeicherte Wahl des Benutzers. */
Choice getChoice();

/** Speichert die Wahl und schaltet die Texte sofort um (neu erzeugte Komponenten). */
void setChoice (Choice);

/** Die tatsaechlich verwendete Sprache. */
bool isGerman();

/** Laedt die Uebersetzung passend zur Wahl. Mehrfach aufrufbar; das Plugin ruft es beim Start. */
void initialise();

/** Nur fuer Tests: Sprache setzen, ohne die Einstellung zu speichern. */
void setForTests (Choice);

/** Inhalt von de.txt (fuer den Test, ob alle Texte uebersetzt sind). */
juce::String getGermanTranslationFile();

/** Anzeigenamen fuer die Auswahl. */
juce::StringArray getChoiceNames();

} // namespace pms::lang
