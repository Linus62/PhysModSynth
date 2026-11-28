#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <atomic>

namespace pms
{

/** Body-Faltung: der Klang aller Stimmen wird mit der Impulsantwort eines Instrumentenkorpus
    gefaltet (juce::dsp::Convolution) - erst dadurch klingt z.B. eine gestrichene Saite nach Geige.

    Impulsantworten:
      - eingebaut: synthetisch erzeugt aus typischen Korpus-Resonanzen (Violine, Cello, Gitarre).
        Die Frequenzen sind Naeherungen aus der Literatur bzw. dem Gedaechtnis, nicht gemessen.
      - eigene WAV-Datei (z.B. eine gemessene Korpus-Impulsantwort - bei fremden Aufnahmen
        die Lizenz pruefen).

    Laden passiert im Message-Thread (Timer schaut, ob sich Auswahl oder Datei geaendert haben),
    gefaltet wird im Audio-Thread. Steht "Body Mix" auf 0, wird nichts gerechnet. */
class BodyConvolution final : private juce::Timer
{
public:
    /** Eintraege des Auswahl-Parameters "Body". Neue Typen nur HINTEN anfuegen. */
    static juce::StringArray getTypeNames (bool translated = false)
    {
        juce::StringArray names { "Violin", "Cello", "Guitar", "WAV file" };

        if (translated)
            for (auto& name : names)
                name = TRANS (name);

        return names;
    }
    static constexpr int fileType = 3;

    explicit BodyConvolution (juce::AudioProcessorValueTreeState& state);
    ~BodyConvolution() override;

    void prepare (double sampleRate, int maxBlockSize);
    void process (juce::dsp::AudioBlock<float>& block);

    /** Eigene Impulsantwort (WAV, AIFF, FLAC). Wird geladen, sobald "WAV-Datei" gewaehlt ist. */
    void setFile (const juce::File& file);
    juce::File getFile() const;

    /** Ergebnis des letzten Ladens, z.B. "Violine (synthetisch, 0.25 s)" oder eine Fehlermeldung. */
    juce::String getStatus() const;

    /** Sofort laden statt auf den Timer zu warten (Message-Thread; fuer Tests). */
    void updateNow()                            { timerCallback(); }

    /** Erzeugt die eingebaute Impulsantwort (Stereo) - oeffentlich fuer Tests und Experimente. */
    static juce::AudioBuffer<float> createBuiltIn (int type, double sampleRate);

private:
    void timerCallback() override;

    std::atomic<float>* typeParam = nullptr;
    std::atomic<float>* mixParam = nullptr;

    juce::dsp::Convolution convolution;
    juce::AudioBuffer<float> dry;
    juce::SmoothedValue<float> wet;
    std::atomic<double> sampleRate { 0.0 };
    bool active = false;

    juce::CriticalSection lock;                 // fuer file / status
    juce::File file;
    juce::String status;
    int loadedType = -1;
    double loadedRate = 0.0;
    juce::File loadedFile;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BodyConvolution)
};

} // namespace pms
