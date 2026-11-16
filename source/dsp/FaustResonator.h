#pragma once

/*  Adapter Faust -> pms::Resonator.

    ACHTUNG: Diese Datei darf nur in einer Uebersetzungseinheit eingebunden werden,
    in der vorher die von Faust erzeugten Klassen (dsp/generated/Faust*.h) eingebunden
    wurden - also nur in der von CMake erzeugten ResonatorRegistry.gen.cpp.
    So bleibt die globale Faust-Klasse `dsp` vom Rest des Projekts isoliert.
*/

#include "Resonator.h"

#include <algorithm>
#include <cctype>
#include <map>

namespace pms
{

/** Sammelt beim Aufruf von buildUserInterface() alle Regler eines Faust-DSPs ein. */
class FaustParamCollector final : public UI, public Meta
{
public:
    struct Entry
    {
        std::string label;
        FAUSTFLOAT* zone = nullptr;
        float min = 0.0f, max = 1.0f, def = 0.0f, step = 0.0f;
        std::map<std::string, std::string> meta;
    };

    std::vector<Entry> entries;
    std::map<std::string, std::string> globalMeta;

    // -- Regler
    void addButton (const char* l, FAUSTFLOAT* z) override                { add (l, z, 0, 0, 1, 1); }
    void addCheckButton (const char* l, FAUSTFLOAT* z) override           { add (l, z, 0, 0, 1, 1); }
    void addVerticalSlider (const char* l, FAUSTFLOAT* z, FAUSTFLOAT i, FAUSTFLOAT a, FAUSTFLOAT b, FAUSTFLOAT s) override   { add (l, z, i, a, b, s); }
    void addHorizontalSlider (const char* l, FAUSTFLOAT* z, FAUSTFLOAT i, FAUSTFLOAT a, FAUSTFLOAT b, FAUSTFLOAT s) override { add (l, z, i, a, b, s); }
    void addNumEntry (const char* l, FAUSTFLOAT* z, FAUSTFLOAT i, FAUSTFLOAT a, FAUSTFLOAT b, FAUSTFLOAT s) override         { add (l, z, i, a, b, s); }

    // -- Metadaten: [unit:s], [scale:log], [tooltip:...] kommen VOR dem zugehoerigen Regler
    void declare (FAUSTFLOAT* zone, const char* key, const char* value) override
    {
        if (zone != nullptr)
            pendingMeta[zone][key] = value;
    }

    void declare (const char* key, const char* value) override { globalMeta[key] = value; }

    // -- Gruppen, Anzeigen, Soundfiles: fuer uns ohne Bedeutung
    void openTabBox (const char*) override {}
    void openHorizontalBox (const char*) override {}
    void openVerticalBox (const char*) override {}
    void closeBox() override {}
    void addHorizontalBargraph (const char*, FAUSTFLOAT*, FAUSTFLOAT, FAUSTFLOAT) override {}
    void addVerticalBargraph (const char*, FAUSTFLOAT*, FAUSTFLOAT, FAUSTFLOAT) override {}
    void addSoundfile (const char*, const char*, Soundfile**) override {}

private:
    void add (const char* label, FAUSTFLOAT* zone, FAUSTFLOAT init, FAUSTFLOAT mn, FAUSTFLOAT mx, FAUSTFLOAT step)
    {
        Entry e;
        e.label = label;
        e.zone = zone;
        e.def = (float) init;
        e.min = (float) mn;
        e.max = (float) mx;
        e.step = (float) step;
        e.meta = pendingMeta[zone];
        entries.push_back (std::move (e));
    }

    std::map<FAUSTFLOAT*, std::map<std::string, std::string>> pendingMeta;
};

inline std::string makeParamId (const std::string& label)
{
    std::string id;

    for (char c : label)
        id += std::isalnum ((unsigned char) c) ? (char) std::tolower ((unsigned char) c) : '_';

    return id;
}

inline bool isVoiceControl (const std::string& label)
{
    return label == "freq" || label == "gain" || label == "gate" || label == "pressure" || label == "timbre";
}

/** Verpackt eine von Faust erzeugte DSP-Klasse als Resonator-Stimme. */
template <typename FaustDsp>
class FaustResonator final : public Resonator
{
public:
    FaustResonator()
    {
        static_assert (sizeof (FAUSTFLOAT) == sizeof (float), "Faust muss mit -single (float) uebersetzt werden");

        // Regler auf ihre Default-Werte setzen (vor init() sind sie uninitialisiert)
        dspInstance.instanceResetUserInterface();

        FaustParamCollector ui;
        dspInstance.buildUserInterface (&ui);

        for (auto& e : ui.entries)
        {
            if      (e.label == "freq")      freq = e.zone;
            else if (e.label == "gain")      gain = e.zone;
            else if (e.label == "gate")      gate = e.zone;
            else if (e.label == "pressure")  pressure = e.zone;
            else if (e.label == "timbre")    timbre = e.zone;
            else                             paramZones.push_back (e.zone);
        }
    }

    void prepare (double sampleRate) override
    {
        // init() setzt auch alle Regler auf ihre Defaults zurueck -> Werte retten
        std::vector<float> saved;
        for (auto* z : paramZones)
            saved.push_back (*z);

        dspInstance.init ((int) sampleRate);

        for (size_t i = 0; i < paramZones.size(); ++i)
            *paramZones[i] = saved[i];

        warmUp ((int) (0.1 * sampleRate));
    }

    void reset() override                  { dspInstance.instanceClear(); }
    int getNumOutputs() const override     { return numOutputs; }

    void process (float** outputs, int numSamples) override
    {
        dspInstance.compute (numSamples, nullptr, outputs);
    }

    /** Liest Name, Beschreibung und Parameterliste aus dem Faust-Code aus. */
    static ResonatorType describe (std::string id)
    {
        FaustDsp probe;
        FaustParamCollector ui;
        probe.buildUserInterface (&ui);
        probe.metadata (&ui);

        ResonatorType type;
        type.id = std::move (id);
        type.name = ui.globalMeta.count ("name") ? ui.globalMeta["name"] : type.id;
        type.description = ui.globalMeta["description"];
        type.visual = ui.globalMeta["visual"];

        for (auto& e : ui.entries)
        {
            if (isVoiceControl (e.label))
                continue;

            ResonatorParam p;
            p.id = makeParamId (e.label);
            p.name = e.label;
            p.unit = e.meta["unit"];
            p.tooltip = e.meta["tooltip"];
            p.logScale = e.meta["scale"] == "log" && e.min > 0.0f;
            p.min = e.min;
            p.max = e.max;
            p.def = e.def;
            p.step = e.step;
            type.params.push_back (std::move (p));
        }

        type.create = [] { return std::make_unique<FaustResonator<FaustDsp>>(); };
        return type;
    }

private:
    /** Laesst das Modell kurz stumm laufen, damit Parameter-Glaetter (si.smoo), die bei 0
        starten, vor der ersten Note auf ihren Sollwert eingeschwungen sind. */
    void warmUp (int numSamples)
    {
        float scratch[64];
        std::vector<float*> outs ((size_t) numOutputs, scratch);

        for (; numSamples > 0; numSamples -= 64)
            dspInstance.compute (64, nullptr, outs.data());
    }

    FaustDsp dspInstance;
    int numOutputs = dspInstance.getNumOutputs();
};

} // namespace pms
