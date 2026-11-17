/*  Offline-Test der Resonator-Schicht (ohne JUCE, ohne DAW).

    Rendert jedes Modell eine Sekunde lang und prueft:
      - Ausgabe ist endlich (kein NaN/Inf) und nicht stumm
      - Pegel bleibt im Rahmen
      - die Grundfrequenz stimmt (Autokorrelation)
    Aufruf:  ctest --preset default      bzw.  Task "Test: Resonatoren"
*/
#include "dsp/Resonator.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
/** Leistung des Signals bei einer Frequenz (Hann-gefensterte DFT an einer Stelle). */
double magnitudeAt (const std::vector<float>& x, double sampleRate, double f)
{
    const double pi = 3.14159265358979323846;
    const auto n = x.size();
    const double w = 2.0 * pi * f / sampleRate;
    double re = 0.0, im = 0.0;

    for (size_t i = 0; i < n; ++i)
    {
        const double hann = 0.5 - 0.5 * std::cos (2.0 * pi * (double) i / (double) (n - 1));
        re += hann * x[i] * std::cos (w * (double) i);
        im += hann * x[i] * std::sin (w * (double) i);
    }

    return re * re + im * im;
}

/** Sucht die Grundfrequenz als Spektralmaximum im Bereich +-60 Cent um den Erwartungswert
    (Hann-gefensterte DFT in 1-Cent-Schritten). Funktioniert auch fuer inharmonische Klaenge. */
double estimatePitch (const std::vector<float>& x, double sampleRate, double expected)
{
    const double pi = 3.14159265358979323846;
    const auto n = x.size();
    double bestMagnitude = -1.0, bestFreq = 0.0;

    for (int cents = -60; cents <= 60; ++cents)
    {
        const double f = expected * std::pow (2.0, cents / 1200.0);

        if (const double magnitude = magnitudeAt (x, sampleRate, f); magnitude > bestMagnitude)
        {
            bestMagnitude = magnitude;
            bestFreq = f;
        }
    }

    return bestFreq;
}
}

int main()
{
    const double sampleRate = 48000.0;
    const int blockSize = 64;
    const float testFreqs[] = { 110.0f, 261.63f, 440.0f };
    int failures = 0;

    for (const auto& type : pms::getResonatorTypes())
    {
        std::printf ("%-8s \"%s\" - %d Parameter\n", type.id.c_str(), type.name.c_str(), (int) type.params.size());

        for (const auto& p : type.params)
            std::printf ("           %-16s %-16s [%g .. %g] default %g %s\n",
                         p.id.c_str(), p.name.c_str(), (double) p.min, (double) p.max, (double) p.def, p.unit.c_str());

        for (float f : testFreqs)
        {
            auto voice = type.create();
            voice->prepare (sampleRate);

            std::vector<std::vector<float>> channels ((size_t) voice->getNumOutputs(), std::vector<float> ((size_t) blockSize));
            std::vector<float*> pointers;
            for (auto& c : channels)
                pointers.push_back (c.data());

            voice->setFrequency (f);
            voice->setGain (0.8f);
            voice->setPressure (0.8f);
            voice->setTimbre (0.5f);
            voice->setGate (true);

            std::vector<float> rendered;
            bool finite = true;
            float peak = 0.0f;

            for (int n = 0; n < (int) sampleRate; n += blockSize)
            {
                voice->process (pointers.data(), blockSize);

                for (float s : channels[0])
                {
                    finite = finite && std::isfinite (s);
                    peak = std::max (peak, std::abs (s));
                    rendered.push_back (s);
                }
            }

            // Tonhoehe aus dem eingeschwungenen Teil bestimmen
            std::vector<float> tail (rendered.begin() + (long) (sampleRate * 0.3), rendered.end());
            const double pitch = finite ? estimatePitch (tail, sampleRate, f) : 0.0;
            const double cents = pitch > 0.0 ? 1200.0 * std::log2 (pitch / f) : 9999.0;

            const bool ok = finite && peak > 0.01f && peak < 4.0f && std::abs (cents) < 15.0;
            failures += ok ? 0 : 1;

            std::printf ("  %7.2f Hz: peak %.3f, gemessen %8.2f Hz (%+6.1f Cent)  %s\n",
                         (double) f, (double) peak, pitch, cents, ok ? "OK" : "FEHLER");

            // Bei einem Fehler: wo klingt das Modell tatsaechlich? (grobe Suche ueber +-1.5 Oktaven)
            if (! ok && finite && peak > 0.001f)
            {
                double best = -1.0, bestFreq = 0.0;

                for (int c = -1800; c <= 1800; c += 10)
                    if (const double m = magnitudeAt (tail, sampleRate, f * std::pow (2.0, c / 1200.0)); m > best)
                    {
                        best = m;
                        bestFreq = f * std::pow (2.0, c / 1200.0);
                    }

                std::printf ("             staerkste Frequenz: %.1f Hz (%+.0f Cent)\n", bestFreq, 1200.0 * std::log2 (bestFreq / f));
            }

            // Zur Information: Pegel bei f/2 und den ersten sechs Teiltoenen (relativ zum staerksten)
            const double ratios[7] = { 0.5, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0 };
            double levels[7] {}, strongest = 1.0e-30;

            for (int k = 0; k < 7; ++k)
                strongest = std::max (strongest, levels[k] = magnitudeAt (tail, sampleRate, f * ratios[k]));

            std::printf ("             f/2 %4.0f dB, Teiltoene 1-6:", 10.0 * std::log10 (levels[0] / strongest + 1.0e-12));
            for (int k = 1; k < 7; ++k)
                std::printf (" %4.0f", 10.0 * std::log10 (levels[k] / strongest + 1.0e-12));
            std::printf (" dB\n");
        }
    }

    std::printf (failures == 0 ? "\nAlle Tests bestanden.\n" : "\n%d Test(s) fehlgeschlagen.\n", failures);
    return failures == 0 ? 0 : 1;
}
