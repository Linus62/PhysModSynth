#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace pms
{

/*  Preset-Verwaltung.

    - Werks-Presets:  Dateien "*.pmpreset" in resources/presets, ins Plugin einkompiliert (BinaryData)
    - User-Presets:   Dateien "*.pmpreset" in <Benutzerdaten>/PhysModSynth/Presets
                      (Windows: %APPDATA%\PhysModSynth\Presets)

    Dateiformat (XML, von Hand editierbar):

        <PhysModPreset name="Nylon" version="1" model="String">
          <Param id="String_decay" value="4.0"/>
          ...
        </PhysModPreset>

    Gespeichert werden echte Werte (keine 0..1-Werte) und der Resonator als ID -
    dadurch bleiben Presets gueltig, wenn spaeter Modelle oder Parameter dazukommen.
    Sendet eine ChangeMessage, wenn sich Liste oder aktuelles Preset aendern.
*/
class PresetManager final : public juce::ChangeBroadcaster
{
public:
    struct Preset
    {
        juce::String name;
        bool isFactory = false;
        juce::File file;                 // nur User-Presets
        juce::String resourceName;       // nur Werks-Presets (BinaryData)
    };

    static constexpr const char* fileExtension = ".pmpreset";

    explicit PresetManager (juce::AudioProcessor& processor);

    /** Liest die Preset-Liste neu ein (Werks-Presets zuerst, dann User-Presets). */
    void refresh();

    const juce::Array<Preset>& getPresets() const   { return presets; }
    int getCurrentIndex() const;
    juce::String getCurrentName() const             { return currentName; }
    void setCurrentName (const juce::String& name);

    bool loadPreset (int index);
    void loadNext()                                 { step (+1); }
    void loadPrevious()                             { step (-1); }

    /** Speichert den aktuellen Zustand als User-Preset (ueberschreibt gleichnamige). */
    bool saveUserPreset (const juce::String& name);
    bool deleteUserPreset (int index);

    static juce::File getUserPresetDirectory();

    // Zustand <-> XML (auch fuer Tests oder Copy & Paste nutzbar)
    std::unique_ptr<juce::XmlElement> createXml (const juce::String& name) const;
    void applyXml (const juce::XmlElement& xml);

    /** Zusaetzlicher Zustand ausserhalb der Host-Parameter (z.B. Korpus-Datei, Code des
        Live-Modells): der Prozessor haengt sich hier ein. Laeuft im Message-Thread. */
    std::function<void (juce::XmlElement&)> onCreateXml;
    std::function<void (const juce::XmlElement&)> onApplyXml;

private:
    void step (int delta);

    juce::AudioProcessor& processor;
    juce::Array<Preset> presets;
    juce::String currentName { "Init" };
};

} // namespace pms
