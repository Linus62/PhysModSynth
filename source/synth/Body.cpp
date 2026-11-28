#include "Body.h"

#include "Parameters.h"

namespace pms
{

namespace
{
    struct Mode
    {
        float frequency;    // Hz
        float q;            // Guete (Ausklingen)
        float level;
    };

    /** Typische Korpus-Resonanzen. Naeherungen, NICHT gemessen:
        Violine: Luftresonanz A0 ~275 Hz, Korpusmoden um 400-550 Hz, Steg-Bereich 2-3 kHz.
        Cello:   etwa eine Duodezime tiefer (A0 ~100 Hz).
        Gitarre: Helmholtz-Luftresonanz ~100 Hz, Deckenmode ~200 Hz, laengeres Nachklingen. */
    struct BodyShape
    {
        const char* name;
        float seconds;          // Laenge der Impulsantwort
        std::vector<Mode> modes;
        float denseFrom, denseTo;   // Bereich der dichten, zufaelligen Moden
        float denseQ;
        int denseCount;
        float denseLevel;
    };

    BodyShape shapeFor (int type)
    {
        switch (type)
        {
            case 1:  return { "Cello", 0.35f,
                              { { 100, 14, 1.0f }, { 145, 16, 0.6f }, { 195, 18, 0.9f }, { 290, 18, 0.7f },
                                { 420, 20, 0.5f }, { 610, 20, 0.4f }, { 1050, 12, 0.3f } },
                              800, 6000, 25, 70, 0.25f };

            case 2:  return { "Guitar", 0.6f,
                              { { 98, 30, 1.0f }, { 196, 35, 0.9f }, { 225, 30, 0.6f }, { 385, 30, 0.6f },
                                { 520, 28, 0.4f }, { 680, 25, 0.35f }, { 1150, 20, 0.25f } },
                              900, 7000, 35, 60, 0.2f };

            default: return { "Violin", 0.25f,
                              { { 275, 14, 1.0f }, { 405, 16, 0.6f }, { 460, 18, 0.9f }, { 540, 18, 0.8f },
                                { 700, 18, 0.4f }, { 1100, 14, 0.4f }, { 2500, 6, 0.7f }, { 3000, 6, 0.5f } },
                              1200, 9000, 25, 80, 0.3f };
        }
    }

    void addMode (float* out, int numSamples, double sampleRate, float frequency, float q, float level, float phase)
    {
        if (frequency >= 0.45 * sampleRate)
            return;

        const auto w = juce::MathConstants<double>::twoPi * frequency / sampleRate;
        const auto decay = std::exp (-juce::MathConstants<double>::pi * frequency / (q * sampleRate));
        double amplitude = level;

        for (int n = 0; n < numSamples; ++n)
        {
            out[n] += (float) (amplitude * std::sin (w * n + phase));
            amplitude *= decay;

            if (amplitude < 1.0e-6)
                break;
        }
    }
}

/** Skaliert eine Impulsantwort so, dass rosa Rauschen (1/f - so etwa faellt das Spektrum
    von Saiten- und Blasinstrumenten ab) gleich laut bleibt. Damit springt die Lautstaerke
    beim Zuschalten des Korpus nicht. Gemessen wird der Frequenzgang auf einem logarithmischen
    Raster von 80 Hz bis 8 kHz; jeder Rasterpunkt zaehlt gleich (= rosa Gewichtung).
    (Normalise::yes von juce::dsp::Convolution normiert auf weisses Rauschen und senkt
    zusaetzlich um 18 dB ab - zu leise und je nach Korpus sehr unterschiedlich.) */
static void normaliseLoudness (juce::AudioBuffer<float>& ir, double sampleRate)
{
    constexpr int numPoints = 120;
    const int length = juce::jmin (ir.getNumSamples(), (int) (1.0 * sampleRate));     // die erste Sekunde genuegt
    double sum = 0.0;

    for (int ch = 0; ch < ir.getNumChannels(); ++ch)
    {
        const auto* x = ir.getReadPointer (ch);

        for (int k = 0; k < numPoints; ++k)
        {
            const auto f = 80.0 * std::pow (100.0, (double) k / (numPoints - 1));
            const auto w = juce::MathConstants<double>::twoPi * f / sampleRate;
            double re = 0.0, im = 0.0;

            for (int n = 0; n < length; ++n)
            {
                re += x[n] * std::cos (w * n);
                im -= x[n] * std::sin (w * n);
            }

            sum += re * re + im * im;
        }
    }

    const auto meanPower = sum / (numPoints * juce::jmax (1, ir.getNumChannels()));

    if (meanPower > 1.0e-12)
        ir.applyGain ((float) (1.0 / std::sqrt (meanPower)));
}

//==============================================================================
juce::AudioBuffer<float> BodyConvolution::createBuiltIn (int type, double sampleRate)
{
    const auto shape = shapeFor (type);
    const int numSamples = juce::jmax (64, (int) (shape.seconds * sampleRate));
    juce::AudioBuffer<float> ir (2, numSamples);
    ir.clear();

    for (int ch = 0; ch < 2; ++ch)
    {
        auto* out = ir.getWritePointer (ch);
        juce::Random random (4711 + 17 * type + ch);       // fest: jedes Mal dieselbe Impulsantwort

        out[0] += 1.5f;                                     // direkter Anteil (Steg -> Luft): glaettet den Frequenzgang

        for (const auto& m : shape.modes)
            addMode (out, numSamples, sampleRate, m.frequency * (1.0f + 0.004f * (float) ch), m.q, 0.08f * m.level, 0.0f);     // 0.08: Resonanzen ragen ~10 dB ueber den direkten Anteil

        // Dichte Moden oberhalb der ersten Resonanzen; links und rechts verschieden -> Raumbreite
        for (int i = 0; i < shape.denseCount; ++i)
        {
            const auto f = shape.denseFrom * std::pow (shape.denseTo / shape.denseFrom, random.nextFloat());
            addMode (out, numSamples, sampleRate, f, shape.denseQ * (0.6f + 0.8f * random.nextFloat()),
                     0.08f * shape.denseLevel * (0.3f + random.nextFloat()) * std::sqrt (shape.denseFrom / f),
                     random.nextFloat() * juce::MathConstants<float>::twoPi);
        }

        // Kurz ein- und am Ende ausblenden
        for (int n = 0; n < juce::jmin (numSamples, 2048); ++n)
            out[numSamples - 1 - n] *= (float) n / 2048.0f;
    }

    return ir;
}

//==============================================================================
BodyConvolution::BodyConvolution (juce::AudioProcessorValueTreeState& state)
{
    typeParam = state.getRawParameterValue (ids::bodyType);
    mixParam = state.getRawParameterValue (ids::bodyMix);
    startTimerHz (5);
}

BodyConvolution::~BodyConvolution()
{
    stopTimer();
}

void BodyConvolution::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate.store (newSampleRate);
    dry.setSize (2, juce::jmax (1, maxBlockSize));
    convolution.prepare ({ newSampleRate, (juce::uint32) juce::jmax (1, maxBlockSize), 2 });
    wet.reset (newSampleRate, 0.05);
    wet.setCurrentAndTargetValue (mixParam->load());
    active = false;
}

void BodyConvolution::setFile (const juce::File& newFile)
{
    const juce::ScopedLock sl (lock);
    file = newFile;
}

juce::File BodyConvolution::getFile() const
{
    const juce::ScopedLock sl (lock);
    return file;
}

juce::String BodyConvolution::getStatus() const
{
    const juce::ScopedLock sl (lock);
    return status;
}

void BodyConvolution::timerCallback()
{
    const auto rate = sampleRate.load();

    if (rate <= 0.0)
        return;

    const int type = juce::roundToInt (typeParam->load());
    const auto currentFile = getFile();

    if (type == loadedType && juce::approximatelyEqual (rate, loadedRate) && (type != fileType || currentFile == loadedFile))
        return;

    loadedType = type;
    loadedRate = rate;
    loadedFile = currentFile;

    juce::String newStatus;

    if (type == fileType)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (currentFile.existsAsFile() ? formats.createReaderFor (currentFile) : nullptr);

        if (reader != nullptr && reader->lengthInSamples > 0)
        {
            // Hoechstens 4 s; Convolution resampelt selbst auf die aktuelle Abtastrate
            const auto length = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (4.0 * reader->sampleRate));
            juce::AudioBuffer<float> ir (juce::jlimit (1, 2, (int) reader->numChannels), length);
            reader->read (&ir, 0, length, 0, true, ir.getNumChannels() > 1);
            normaliseLoudness (ir, reader->sampleRate);
            const auto stereo = ir.getNumChannels() > 1 ? juce::dsp::Convolution::Stereo::yes : juce::dsp::Convolution::Stereo::no;

            convolution.loadImpulseResponse (std::move (ir), reader->sampleRate, stereo,
                                             juce::dsp::Convolution::Trim::yes, juce::dsp::Convolution::Normalise::no);
            newStatus = currentFile.getFileName();
        }
        else if (currentFile.existsAsFile())
        {
            newStatus = TRANS ("not a readable audio format: ") + currentFile.getFileName();
        }
        else
        {
            newStatus = currentFile == juce::File() ? TRANS ("no WAV file chosen") : TRANS ("file missing: ") + currentFile.getFullPathName();
        }
    }
    else
    {
        auto ir = createBuiltIn (type, rate);
        const auto seconds = (double) ir.getNumSamples() / rate;
        normaliseLoudness (ir, rate);
        convolution.loadImpulseResponse (std::move (ir), rate, juce::dsp::Convolution::Stereo::yes,
                                         juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
        newStatus = TRANS (juce::String (shapeFor (type).name)) + " (" + TRANS ("synthetic") + ", " + juce::String (seconds, 2) + " s)";
    }

    const juce::ScopedLock sl (lock);
    status = newStatus;
}

void BodyConvolution::process (juce::dsp::AudioBlock<float>& block)
{
    const auto mix = mixParam->load();
    wet.setTargetValue (mix);

    if (mix <= 0.0005f && ! wet.isSmoothing())
    {
        if (active)
            convolution.reset();

        active = false;
        return;
    }

    active = true;
    const auto numSamples = (int) block.getNumSamples();

    if (dry.getNumSamples() < numSamples)
        dry.setSize (2, numSamples, false, false, true);

    for (int ch = 0; ch < 2; ++ch)
        dry.copyFrom (ch, 0, block.getChannelPointer ((size_t) ch), numSamples);

    convolution.process (juce::dsp::ProcessContextReplacing<float> (block));

    // Mischen: trocken und gefaltet. Gleiche Lautheit (normaliseLoudness) -> linear ueberblenden.
    auto* left = block.getChannelPointer (0);
    auto* right = block.getChannelPointer (1);
    const auto* dryLeft = dry.getReadPointer (0);
    const auto* dryRight = dry.getReadPointer (1);

    for (int i = 0; i < numSamples; ++i)
    {
        const auto w = wet.getNextValue();
        left[i] = dryLeft[i] + w * (left[i] - dryLeft[i]);
        right[i] = dryRight[i] + w * (right[i] - dryRight[i]);
    }
}

} // namespace pms
