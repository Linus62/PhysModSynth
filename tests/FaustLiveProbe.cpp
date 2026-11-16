/*  Machbarkeitsversuch "Faust live im Plugin":

    Uebersetzt dsp/<Name>.dsp zur Laufzeit mit libfaust (faust.dll) - einmal ueber LLVM
    (Maschinencode) und einmal ueber den Interpreter - und misst, wie schnell eine Stimme
    im Vergleich zum fest einkompilierten Modell rechnet.

    Verwendet bewusst die C-Schnittstelle von libfaust: faust.dll ist mit einer anderen
    C++-Laufzeit gebaut als dieses Projekt (statische Runtime), std::string darf die
    DLL-Grenze deshalb nicht ueberqueren.

    Aufruf:  FaustLiveProbe <dsp-Ordner> <Faust-Bibliotheksordner>
*/
#include "dsp/Resonator.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "faust/dsp/llvm-dsp-c.h"
#include "faust/dsp/interpreter-dsp-c.h"

namespace
{
const int sampleRate = 48000;
const int blockSize = 64;
const double renderSeconds = 10.0;

/** Sammelt die Regler eines zur Laufzeit erzeugten DSPs ueber die C-Schnittstelle ein. */
struct Controls
{
    std::map<std::string, FAUSTFLOAT*> zones;

    static void box (void*, const char*) {}
    static void close (void*) {}
    static void button (void* self, const char* label, FAUSTFLOAT* zone)   { static_cast<Controls*> (self)->zones[label] = zone; }
    static void slider (void* self, const char* label, FAUSTFLOAT* zone, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT)   { static_cast<Controls*> (self)->zones[label] = zone; }
    static void bargraph (void*, const char*, FAUSTFLOAT*, FAUSTFLOAT, FAUSTFLOAT) {}
    static void soundfile (void*, const char*, const char*, struct Soundfile**) {}
    static void declare (void*, FAUSTFLOAT*, const char*, const char*) {}

    UIGlue glue()
    {
        UIGlue g {};
        g.uiInterface = this;
        g.openTabBox = g.openHorizontalBox = g.openVerticalBox = box;
        g.closeBox = close;
        g.addButton = g.addCheckButton = button;
        g.addVerticalSlider = g.addHorizontalSlider = g.addNumEntry = slider;
        g.addHorizontalBargraph = g.addVerticalBargraph = bargraph;
        g.addSoundfile = soundfile;
        g.declare = declare;
        return g;
    }

    void set (const char* label, float value)
    {
        if (auto it = zones.find (label); it != zones.end())
            *it->second = value;
    }

    void playNote()
    {
        set ("freq", 261.63f);
        set ("gain", 0.8f);
        set ("pressure", 0.8f);
        set ("timbre", 0.5f);
        set ("gate", 1.0f);
    }
};

struct Result
{
    double seconds = 0.0;
    float peak = 0.0f;
    bool finite = true;
};

/** Rendert renderSeconds Audio und misst die Rechenzeit. */
template <typename Compute>
Result measure (int numOutputs, Compute&& compute)
{
    std::vector<std::vector<float>> channels ((size_t) numOutputs, std::vector<float> ((size_t) blockSize));
    std::vector<float*> pointers;
    for (auto& c : channels)
        pointers.push_back (c.data());

    Result result;
    const auto start = std::chrono::steady_clock::now();

    for (int n = 0; n < (int) (renderSeconds * sampleRate); n += blockSize)
    {
        compute (pointers.data(), blockSize);

        for (float s : channels[0])
        {
            result.finite = result.finite && std::isfinite (s);
            result.peak = std::max (result.peak, std::abs (s));
        }
    }

    result.seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    return result;
}

void report (const char* what, const Result& r, double compileSeconds)
{
    // Anteil einer CPU, den EINE Stimme in Echtzeit braucht; daraus die Zahl moeglicher Stimmen
    const double load = r.seconds / renderSeconds;

    std::printf ("    %-22s", what);
    if (compileSeconds >= 0.0)
        std::printf (" uebersetzt in %5.2f s,", compileSeconds);
    else
        std::printf ("                       ");

    std::printf (" Last pro Stimme %6.3f %%  (%4.0f Stimmen pro Kern)  Peak %.3f%s\n",
                 100.0 * load, 1.0 / load, (double) r.peak, r.finite ? "" : "  NICHT ENDLICH");
}

double secondsSince (std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
}
}

int main (int argc, char* argv[])
{
    if (argc < 3)
    {
        std::printf ("Aufruf: FaustLiveProbe <dsp-Ordner> <Faust-Bibliotheksordner>\n");
        return 2;
    }

    const std::string dspFolder = argv[1], libraryFolder = argv[2];
    const char* compilerArgs[] = { "-I", libraryFolder.c_str(), "-I", dspFolder.c_str() };
    const int numArgs = 4;
    int failures = 0;

    std::printf ("libfaust %s\n", getCLibFaustVersion());

   #ifdef PMS_PROBE_LLVM
    {
        char* target = getCDSPMachineTarget();
        std::printf ("LLVM-Ziel: %s\n", target != nullptr ? target : "(keins)");
    }
   #endif

    for (const auto& type : pms::getResonatorTypes())
    {
        std::ifstream file (dspFolder + "/" + type.id + ".dsp", std::ios::binary);
        std::stringstream code;
        code << file.rdbuf();

        std::printf ("\n%s (%s.dsp, %d Zeichen)\n", type.name.c_str(), type.id.c_str(), (int) code.str().size());

        // ---- 1. fest einkompiliert (so laeuft das Plugin heute) ---------------------
        {
            auto voice = type.create();
            voice->prepare (sampleRate);
            voice->setFrequency (261.63f);
            voice->setGain (0.8f);
            voice->setPressure (0.8f);
            voice->setTimbre (0.5f);
            voice->setGate (true);

            report ("einkompiliert:", measure (voice->getNumOutputs(), [&] (float** out, int n) { voice->process (out, n); }), -1.0);
        }

       #ifdef PMS_PROBE_LLVM
        // ---- 2. zur Laufzeit ueber LLVM ---------------------------------------------
        {
            char error[4096] = "";
            const auto start = std::chrono::steady_clock::now();
            auto* factory = createCDSPFactoryFromString (type.id.c_str(), code.str().c_str(), numArgs, compilerArgs, "", error, -1);
            const auto compileSeconds = secondsSince (start);

            if (factory == nullptr)
            {
                std::printf ("    LLVM:                  FEHLER: %s\n", error);
                ++failures;
            }
            else
            {
                auto* instance = createCDSPInstance (factory);
                initCDSPInstance (instance, sampleRate);

                Controls controls;
                auto glue = controls.glue();
                buildUserInterfaceCDSPInstance (instance, &glue);
                controls.playNote();

                const auto result = measure (getNumOutputsCDSPInstance (instance),
                                             [&] (float** out, int n) { computeCDSPInstance (instance, n, nullptr, out); });
                report ("live, LLVM:", result, compileSeconds);
                failures += (result.finite && result.peak > 0.01f) ? 0 : 1;

                deleteCDSPInstance (instance);
                deleteCDSPFactory (factory);
            }
        }
       #endif

        // ---- 3. zur Laufzeit ueber den Interpreter --------------------------------------
        {
            char error[4096] = "";
            const auto start = std::chrono::steady_clock::now();
            auto* factory = createCInterpreterDSPFactoryFromString (type.id.c_str(), code.str().c_str(), numArgs, compilerArgs, error);
            const auto compileSeconds = secondsSince (start);

            if (factory == nullptr)
            {
                std::printf ("    Interpreter:           FEHLER: %s\n", error);
                ++failures;
            }
            else
            {
                auto* instance = createCInterpreterDSPInstance (factory);
                initCInterpreterDSPInstance (instance, sampleRate);

                Controls controls;
                auto glue = controls.glue();
                buildUserInterfaceCInterpreterDSPInstance (instance, &glue);
                controls.playNote();

                const auto result = measure (getNumOutputsCInterpreterDSPInstance (instance),
                                             [&] (float** out, int n) { computeCInterpreterDSPInstance (instance, n, nullptr, out); });
                report ("live, Interpreter:", result, compileSeconds);
                failures += (result.finite && result.peak > 0.01f) ? 0 : 1;

                deleteCInterpreterDSPInstance (instance);
                deleteCInterpreterDSPFactory (factory);
            }
        }
    }

    // ---- Fehlermeldung bei kaputtem Code ------------------------------------------------
    {
        char error[4096] = "";
        auto* factory = createCInterpreterDSPFactoryFromString ("Broken", "import(\"stdfaust.lib\");\nprocess = os.osc(440) : nichtDefiniert;\n",
                                                                numArgs, compilerArgs, error);
        std::printf ("\nFehlerhafter Code -> %s\n    Meldung: %s\n", factory == nullptr ? "abgelehnt (gut)" : "angenommen (?)", error);

        if (factory != nullptr)
            deleteCInterpreterDSPFactory (factory);
    }

    std::printf (failures == 0 ? "\nVersuch erfolgreich.\n" : "\n%d Problem(e).\n", failures);
    return failures == 0 ? 0 : 1;
}
