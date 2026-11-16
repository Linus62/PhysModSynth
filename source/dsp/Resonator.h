#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

/*  Resonator-Schicht: bewusst frei von JUCE- und Faust-Headern.

    Ein Resonator ist EINE Stimme eines physikalischen Modells (Saite, Roehre, ...).
    Die Synth-Schicht (source/synth) kennt nur diese Schnittstelle. Wie das Modell
    implementiert ist - Faust (FaustResonator.h) oder handgeschriebenes C++ -,
    spielt fuer den Rest des Plugins keine Rolle.
*/
namespace pms
{

/** Beschreibung eines Modell-Parameters (wird zu einem Plugin-Parameter + Drehknopf). */
struct ResonatorParam
{
    std::string id;        // z.B. "pluck_position"
    std::string name;      // z.B. "Pluck Position"
    std::string unit;      // z.B. "s"
    std::string tooltip;
    float min = 0.0f, max = 1.0f, def = 0.0f, step = 0.0f;
    bool  logScale = false;
};

/** Eine Stimme eines Modells. Alle Methoden ausser dem Konstruktor sind echtzeitfaehig. */
class Resonator
{
public:
    virtual ~Resonator() = default;

    virtual void prepare (double sampleRate) = 0;

    /** Loescht den inneren Zustand (Delay-Lines, Filter), behaelt die Parameterwerte. */
    virtual void reset() = 0;

    virtual int getNumOutputs() const = 0;

    /** Rendert numSamples in outputs[0 .. getNumOutputs()-1] (ueberschreibend). */
    virtual void process (float** outputs, int numSamples) = 0;

    // ---- Stimmen-Steuerung (siehe dsp/voice.lib) ------------------------------
    void setFrequency (float hz)   { *freq = hz; }
    void setGain (float gain01)    { *gain = gain01; }
    void setGate (bool isDown)     { *gate = isDown ? 1.0f : 0.0f; }
    void setPressure (float z01)   { *pressure = z01; }
    void setTimbre (float y01)     { *timbre = y01; }

    // ---- Modell-Parameter, Reihenfolge wie ResonatorType::params --------------
    int  getNumParams() const              { return (int) paramZones.size(); }
    void setParam (int index, float value) { *paramZones[(size_t) index] = value; }

protected:
    // Zeigen auf die Regler des Modells. Fehlt einem Modell ein Regler,
    // bleibt der Zeiger auf "unused" und Schreibzugriffe laufen ins Leere.
    float  unused = 0.0f;
    float* freq = &unused;
    float* gain = &unused;
    float* gate = &unused;
    float* pressure = &unused;
    float* timbre = &unused;
    std::vector<float*> paramZones;
};

/** Ein waehlbares Modell: Metadaten + Fabrikfunktion fuer Stimmen. */
struct ResonatorType
{
    std::string id;            // stabil, wird in Presets gespeichert, z.B. "String"
    std::string name;          // Anzeigename, z.B. "Saite"
    std::string description;
    std::string visual;        // Art der animierten Darstellung (ui/ResonatorView): "string", "clarinet", "flute", "sax", "modal"
    std::vector<ResonatorParam> params;
    std::function<std::unique_ptr<Resonator>()> create;
};

/** Alle einkompilierten Modelle. Die Definition wird von CMake erzeugt
    (cmake/Resonators.cmake -> ResonatorRegistry.gen.cpp).
    Die Reihenfolge entspricht der Liste in CMakeLists.txt. */
const std::vector<ResonatorType>& getResonatorTypes();

} // namespace pms
