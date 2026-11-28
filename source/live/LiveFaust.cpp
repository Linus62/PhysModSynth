#include "LiveFaust.h"

#include <map>

#if PMS_FAUST_LIVE
 // C-Schnittstelle von libfaust: faust.dll ist mit einer anderen C++-Laufzeit gebaut als
 // dieses Projekt, std::string darf die DLL-Grenze deshalb nicht ueberqueren.
 #include "faust/dsp/llvm-dsp-c.h"
 #include "faust/dsp/libfaust-c.h"      // generateCAuxFilesFromString (Blockdiagramme)

 #if JUCE_WINDOWS
  #define NOMINMAX
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
 #endif
#endif

namespace pms
{

//==============================================================================
// libfaust finden und laden
//==============================================================================
namespace
{
    struct FaustLibrary
    {
        bool loaded = false;
        juce::String reason;
        juce::String libraryFolder;         // Ordner mit stdfaust.lib usw.

        FaustLibrary()
        {
           #if PMS_FAUST_LIVE
            // Kandidaten: neben dem Plugin, dann die Faust-Installation, mit der gebaut wurde
            const auto moduleFolder = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
            const juce::File installRoot (PMS_FAUST_ROOT);

            for (const auto& folder : { moduleFolder.getChildFile ("faust"), installRoot.getChildFile ("share/faust") })
                if (libraryFolder.isEmpty() && folder.getChildFile ("stdfaust.lib").existsAsFile())
                    libraryFolder = folder.getFullPathName();

           #if JUCE_WINDOWS
            // faust.dll ist verzoegert gebunden (/DELAYLOAD): hier mit vollem Pfad laden,
            // danach finden die Aufrufe das Modul von selbst.
            for (const auto& dll : { moduleFolder.getChildFile ("faust.dll"), installRoot.getChildFile ("lib/faust.dll") })
                if (! loaded && dll.existsAsFile())
                    loaded = LoadLibraryExW (dll.getFullPathName().toWideCharPointer(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH) != nullptr;

            if (! loaded)
                reason = TRANS ("faust.dll was not found (searched next to the plugin and in %1).").replace ("%1", installRoot.getChildFile ("lib").getFullPathName());
           #else
            loaded = true;
           #endif

            if (loaded && libraryFolder.isEmpty())
            {
                loaded = false;
                reason = TRANS ("The Faust libraries (stdfaust.lib) were not found.");
            }
           #else
            reason = TRANS ("This plugin was built without Faust live support (CMake option PMS_FAUST_LIVE, needs a Faust installation).");
           #endif
        }
    };

    const FaustLibrary& faustLibrary()
    {
        static const FaustLibrary library;
        return library;
    }

   #if PMS_FAUST_LIVE
    // libfaust wird nur aus dem Message-Thread benutzt (ausser compute); der Lock schuetzt
    // gegen den seltenen Fall mehrerer Plugin-Instanzen mit verschiedenen Message-Threads.
    juce::CriticalSection& faustLock()
    {
        static juce::CriticalSection lock;
        return lock;
    }

    std::string makeParamId (const std::string& label)
    {
        std::string id;
        for (char c : label)
            id += std::isalnum ((unsigned char) c) ? (char) std::tolower ((unsigned char) c) : '_';
        return id;
    }

    /** Sammelt Regler und Metadaten eines DSPs ueber die C-Schnittstelle ein. */
    struct Collector
    {
        struct Entry
        {
            std::string label;
            FAUSTFLOAT* zone = nullptr;
            float min = 0.0f, max = 1.0f, def = 0.0f, step = 0.0f;
            std::map<std::string, std::string> meta;
        };

        std::vector<Entry> entries;
        std::map<FAUSTFLOAT*, std::map<std::string, std::string>> pendingMeta;
        std::map<std::string, std::string> globalMeta;

        void add (const char* label, FAUSTFLOAT* zone, float init, float mn, float mx, float step)
        {
            Entry e;
            e.label = label;
            e.zone = zone;
            e.def = init;
            e.min = mn;
            e.max = mx;
            e.step = step;
            e.meta = pendingMeta[zone];
            entries.push_back (std::move (e));
        }

        static Collector& self (void* p)   { return *static_cast<Collector*> (p); }

        static void box (void*, const char*) {}
        static void close (void*) {}
        static void button (void* p, const char* l, FAUSTFLOAT* z)   { self (p).add (l, z, 0, 0, 1, 1); }
        static void slider (void* p, const char* l, FAUSTFLOAT* z, FAUSTFLOAT i, FAUSTFLOAT a, FAUSTFLOAT b, FAUSTFLOAT s)   { self (p).add (l, z, i, a, b, s); }
        static void bargraph (void*, const char*, FAUSTFLOAT*, FAUSTFLOAT, FAUSTFLOAT) {}
        static void soundfile (void*, const char*, const char*, struct Soundfile**) {}
        static void declare (void* p, FAUSTFLOAT* zone, const char* key, const char* value)
        {
            if (zone != nullptr)
                self (p).pendingMeta[zone][key] = value;
        }
        static void metaDeclare (void* p, const char* key, const char* value)   { self (p).globalMeta[key] = value; }

        UIGlue uiGlue()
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

        MetaGlue metaGlue()
        {
            MetaGlue g {};
            g.metaInterface = this;
            g.declare = metaDeclare;
            return g;
        }
    };

    bool isVoiceControl (const std::string& label)
    {
        return label == "freq" || label == "gain" || label == "gate" || label == "pressure" || label == "timbre";
    }

    /** Eine Stimme eines zur Laufzeit uebersetzten Programms. */
    class LiveResonator final : public Resonator
    {
    public:
        LiveResonator (std::shared_ptr<const LiveProgram> programToUse, llvm_dsp* instanceToOwn)
            : program (std::move (programToUse)), instance (instanceToOwn)
        {
            numOutputs = getNumOutputsCDSPInstance (instance);
            instanceResetUserInterfaceCDSPInstance (instance);

            Collector collector;
            auto glue = collector.uiGlue();
            buildUserInterfaceCDSPInstance (instance, &glue);

            for (auto& e : collector.entries)
            {
                if      (e.label == "freq")      freq = e.zone;
                else if (e.label == "gain")      gain = e.zone;
                else if (e.label == "gate")      gate = e.zone;
                else if (e.label == "pressure")  pressure = e.zone;
                else if (e.label == "timbre")    timbre = e.zone;
                else                             paramZones.push_back (e.zone);
            }

            // Ein Modell mit mehr als zwei Ausgaengen: die uebrigen landen in einem Abfallpuffer
            outputPointers.resize ((size_t) juce::jmax (2, numOutputs), nullptr);
        }

        ~LiveResonator() override
        {
            const juce::ScopedLock lock (faustLock());
            deleteCDSPInstance (instance);
        }

        void prepare (double sampleRate) override
        {
            // init() setzt die Regler auf ihre Defaults zurueck -> Werte retten
            std::vector<float> saved;
            for (auto* z : paramZones)
                saved.push_back (*z);

            initCDSPInstance (instance, (int) sampleRate);

            for (size_t i = 0; i < paramZones.size(); ++i)
                *paramZones[i] = saved[i];

            // kurz stumm laufen lassen, damit Parameter-Glaetter (si.smoo) eingeschwungen sind
            float scratch[64];
            for (auto& p : outputPointers)
                p = scratch;

            for (int n = (int) (0.1 * sampleRate); n > 0; n -= 64)
                computeCDSPInstance (instance, 64, nullptr, outputPointers.data());
        }

        void reset() override                  { instanceClearCDSPInstance (instance); }
        int getNumOutputs() const override     { return juce::jmin (2, numOutputs); }

        void process (float** outputs, int numSamples) override
        {
            if (numOutputs <= 2)
            {
                computeCDSPInstance (instance, numSamples, nullptr, outputs);
                return;
            }

            // mehr als zwei Ausgaenge: nur die ersten beiden verwenden
            jassert (numSamples <= (int) std::size (spare));
            outputPointers[0] = outputs[0];
            outputPointers[1] = outputs[1];
            for (size_t ch = 2; ch < outputPointers.size(); ++ch)
                outputPointers[ch] = spare;

            computeCDSPInstance (instance, juce::jmin (numSamples, (int) std::size (spare)), nullptr, outputPointers.data());
        }

    private:
        std::shared_ptr<const LiveProgram> program;     // haelt die Factory am Leben
        llvm_dsp* instance = nullptr;
        int numOutputs = 1;
        std::vector<float*> outputPointers;
        float spare[512] {};
    };
   #endif
}

//==============================================================================
// LiveProgram
//==============================================================================
LiveProgram::~LiveProgram()
{
   #if PMS_FAUST_LIVE
    if (factory != nullptr)
    {
        const juce::ScopedLock lock (faustLock());
        deleteCDSPFactory (static_cast<llvm_dsp_factory*> (factory));
    }
   #endif
}

std::shared_ptr<const LiveProgram> LiveProgram::compile (const juce::String& code, juce::String& error)
{
    if (! faustLibrary().loaded)
    {
        error = faustLibrary().reason;
        return nullptr;
    }

   #if PMS_FAUST_LIVE
    const juce::ScopedLock lock (faustLock());

    const auto libraryFolder = faustLibrary().libraryFolder.toStdString();
    const char* arguments[] = { "-I", libraryFolder.c_str() };
    char message[4096] = "";

    auto* factory = createCDSPFactoryFromString ("Live", code.toRawUTF8(), 2, arguments, "", message, -1);

    if (factory == nullptr)
    {
        error = juce::String::fromUTF8 (message).trim();

        if (error.isEmpty())
            error = TRANS ("The Faust compiler rejected the code without a message.");

        return nullptr;
    }

    std::shared_ptr<LiveProgram> program (new LiveProgram());
    program->factory = factory;
    program->code = code;

    // Eine Probe-Instanz liefert Ein-/Ausgaenge, Regler und Metadaten
    auto* probe = createCDSPInstance (factory);

    if (probe == nullptr)
    {
        error = TRANS ("Could not create an instance from the compiled code.");
        return nullptr;
    }

    const int numInputs = getNumInputsCDSPInstance (probe);
    program->numOutputs = getNumOutputsCDSPInstance (probe);

    Collector collector;
    auto uiGlue = collector.uiGlue();
    auto metaGlue = collector.metaGlue();
    buildUserInterfaceCDSPInstance (probe, &uiGlue);
    metadataCDSPInstance (probe, &metaGlue);
    deleteCDSPInstance (probe);

    if (numInputs != 0 || program->numOutputs < 1)
    {
        error = TRANS ("A resonator must not have inputs and needs at least one output (found: %1 inputs, %2 outputs).\nSo the last line should look like:  process = ... ;   without open inputs.")
                    .replace ("%1", juce::String (numInputs)).replace ("%2", juce::String (program->numOutputs));
        return nullptr;
    }

    program->name = collector.globalMeta.count ("name") ? collector.globalMeta["name"] : "Live";
    program->description = collector.globalMeta["description"];
    program->visual = collector.globalMeta["visual"];

    for (auto& e : collector.entries)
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
        program->params.push_back (std::move (p));
    }

    return program;
   #else
    juce::ignoreUnused (code);
    return nullptr;
   #endif
}

std::unique_ptr<Resonator> LiveProgram::createVoice() const
{
   #if PMS_FAUST_LIVE
    const juce::ScopedLock lock (faustLock());

    // shared_from_this waere schoener, aber der Aufrufer (LiveEngine) haelt das Programm ohnehin
    if (auto* instance = createCDSPInstance (static_cast<llvm_dsp_factory*> (factory)))
        return std::make_unique<LiveResonator> (nullptr, instance);
   #endif

    return nullptr;
}

//==============================================================================
// LiveEngine
//==============================================================================
LiveEngine::LiveEngine (int voices) : numVoices (voices)
{
    startTimerHz (10);
}

LiveEngine::~LiveEngine()
{
    stopTimer();
    cancelPendingUpdate();

    // Der Audio-Thread laeuft nicht mehr: alle Saetze gehoeren jetzt uns
    delete pending.exchange (nullptr);
    delete retired.exchange (nullptr);
    delete audioSet;
}

bool LiveEngine::isAvailable()                     { return faustLibrary().loaded; }

//==============================================================================
namespace
{
    juce::File& userInstrumentFolderOverride()
    {
        static juce::File folder;
        return folder;
    }
}

juce::File LiveEngine::getUserInstrumentFolder()
{
    if (userInstrumentFolderOverride() != juce::File())
        return userInstrumentFolderOverride();

    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile (JucePlugin_Name)
               .getChildFile ("Instruments");
}

void LiveEngine::setUserInstrumentFolder (const juce::File& folder)
{
    userInstrumentFolderOverride() = folder;
}

juce::Array<juce::File> LiveEngine::getUserInstruments()
{
    auto files = getUserInstrumentFolder().findChildFiles (juce::File::findFiles, false, "*.dsp");

    struct ByName
    {
        static int compareElements (const juce::File& a, const juce::File& b)
        {
            return a.getFileName().compareNatural (b.getFileName());
        }
    } comparator;

    files.sort (comparator);
    return files;
}

juce::File LiveEngine::findUserInstrument (const juce::String& fileName)
{
    if (fileName.isEmpty())
        return {};

    const auto file = getUserInstrumentFolder().getChildFile (juce::File::createLegalFileName (fileName));
    return file.existsAsFile() ? file : juce::File();
}

bool LiveEngine::loadFile (const juce::File& file)
{
    if (! file.existsAsFile())
    {
        setMessages (TRANS ("File not found: ") + file.getFullPathName(), false);
        sendChangeMessage();
        return false;
    }

    setCurrentFile (file);
    useDefaultValuesOnNextCompile();
    return compile (file.loadFileAsString());
}

juce::File LiveEngine::getCurrentFile() const
{
    const juce::ScopedLock lock (textLock);
    return currentFile;
}

void LiveEngine::setCurrentFile (const juce::File& file)
{
    const juce::ScopedLock lock (textLock);
    currentFile = file;
}

bool LiveEngine::saveToCurrentFile()
{
    const auto file = getCurrentFile();

    if (file == juce::File())
        return false;

    file.getParentDirectory().createDirectory();
    return file.replaceWithText (getDraft(), false, false, nullptr);     // Zeilenenden unveraendert lassen
}
juce::String LiveEngine::getUnavailableReason()    { return faustLibrary().reason; }

juce::File LiveEngine::createDiagrams (const juce::String& code, const juce::File& folder, juce::String& error)
{
    if (! faustLibrary().loaded)
    {
        error = faustLibrary().reason;
        return {};
    }

   #if PMS_FAUST_LIVE
    folder.createDirectory();

    const auto libraryFolder = faustLibrary().libraryFolder.toStdString();
    const auto outputFolder = folder.getFullPathName().toStdString();
    const char* arguments[] = { "-I", libraryFolder.c_str(), "-svg", "-O", outputFolder.c_str() };
    char message[4096] = "";
    bool ok = false;

    {
        const juce::ScopedLock lock (faustLock());
        ok = generateCAuxFilesFromString ("Diagramm", code.toRawUTF8(), 5, arguments, message);
    }

    // Faust legt einen Unterordner "<name>-svg" an; die oberste Ebene heisst process.svg
    for (const auto& file : folder.findChildFiles (juce::File::findFiles, true, "process.svg"))
        if (ok)
            return file;

    error = juce::String::fromUTF8 (message).trim();

    if (error.isEmpty())
        error = TRANS ("The Faust compiler did not create a block diagram.");

    return {};
   #else
    juce::ignoreUnused (code, folder);
    error = faustLibrary().reason;
    return {};
   #endif
}

//==============================================================================
juce::String LiveEngine::getDraft() const
{
    const juce::ScopedLock lock (textLock);
    return draft;
}

void LiveEngine::setDraft (const juce::String& code)
{
    const juce::ScopedLock lock (textLock);
    draft = code;
}

juce::String LiveEngine::getRunningCode() const
{
    const juce::ScopedLock lock (textLock);
    return runningCode;
}

juce::String LiveEngine::getMessages() const
{
    const juce::ScopedLock lock (textLock);
    return messages;
}

void LiveEngine::setMessages (const juce::String& text, bool ok)
{
    const juce::ScopedLock lock (textLock);
    messages = text;
    lastOk = ok;
}

//==============================================================================
bool LiveEngine::compile (const juce::String& code)
{
    JUCE_ASSERT_MESSAGE_THREAD
    setDraft (code);
    draftNeedsCompile.store (false);
    collectRetired();

    juce::String error;
    const auto start = juce::Time::getMillisecondCounterHiRes();
    auto program = LiveProgram::compile (code, error);

    if (program == nullptr)
    {
        // Das klingende Modell bleibt unangetastet
        setMessages (error + (getRunningCode().isNotEmpty() ? "\n\n" + TRANS ("The last version that compiled keeps sounding.")
                                                            : ""),
                     false);
        sendChangeMessage();
        return false;
    }

    // ---- neuen Satz Stimmen vollstaendig vorbereiten -----------------------------
    auto set = std::make_unique<LiveVoiceSet>();
    set->program = program;
    set->sampleRate = sampleRate.load();
    set->values = std::vector<std::atomic<float>> (program->params.size());

    for (size_t i = 0; i < program->params.size(); ++i)
    {
        const auto& p = program->params[i];
        float value = p.def;

        // Reglerstellung behalten, wenn es den Regler vorher schon gab
        if (restoredValues.containsKey (juce::String (p.id)))
            value = restoredValues[juce::String (p.id)].getFloatValue();
        else if (uiSet != nullptr && ! discardOldValues)
            for (size_t k = 0; k < uiSet->program->params.size(); ++k)
                if (uiSet->program->params[k].id == p.id)
                    value = uiSet->values[k].load();

        set->values[i].store (juce::jlimit (p.min, p.max, value));
    }

    restoredValues.clear();
    discardOldValues = false;

    for (int i = 0; i < numVoices; ++i)
    {
        auto voice = program->createVoice();

        if (voice == nullptr)
        {
            setMessages (TRANS ("Could not create voices for the compiled code."), false);
            sendChangeMessage();
            return false;
        }

        for (size_t k = 0; k < set->values.size() && (int) k < voice->getNumParams(); ++k)
            voice->setParam ((int) k, set->values[k].load());

        voice->prepare (set->sampleRate);
        set->voices.push_back (std::move (voice));
    }

    const auto milliseconds = juce::Time::getMillisecondCounterHiRes() - start;

    // ---- an den Audio-Thread uebergeben ---------------------------------------------
    uiSet = set.get();
    delete pending.exchange (set.release());    // ein noch nicht uebernommener Vorgaenger gehoert uns

    {
        const juce::ScopedLock lock (textLock);
        runningCode = code;

        if (history.isEmpty() || history[history.size() - 1] != code)
            history.add (code);

        while (history.size() > 50)
            history.remove (0);
    }

    const auto outputs = program->numOutputs == 1 ? TRANS ("1 output (mono)")
                                                   : TRANS ("%1 outputs").replace ("%1", juce::String (program->numOutputs))
                                                         + (program->numOutputs > 2 ? TRANS (" - only the first two are used") : juce::String());

    setMessages (TRANS ("OK - compiled in %1 ms.").replace ("%1", juce::String (juce::roundToInt (milliseconds)))
                     + "   " + TRANS ("%1 controls").replace ("%1", juce::String (program->params.size()))
                     + ", " + outputs
                     + ".   " + TRANS ("Version %1.").replace ("%1", juce::String (history.size())),
                 true);
    sendChangeMessage();
    return true;
}

void LiveEngine::ensureRunning()
{
    const bool restored = draftNeedsCompile.exchange (false);

    if ((restored || uiSet == nullptr) && getDraft().isNotEmpty())
        compile (getDraft());
}

void LiveEngine::restoreDraft (const juce::String& code)
{
    setDraft (code);
    draftNeedsCompile.store (true);
}

bool LiveEngine::revertToPrevious()
{
    juce::String previous;

    {
        const juce::ScopedLock lock (textLock);

        if (history.size() < 2)
            return false;

        history.remove (history.size() - 1);
        previous = history[history.size() - 1];
    }

    return compile (previous);
}

//==============================================================================
float LiveEngine::getValue (int paramIndex) const
{
    return uiSet != nullptr && juce::isPositiveAndBelow (paramIndex, (int) uiSet->values.size())
             ? uiSet->values[(size_t) paramIndex].load() : 0.0f;
}

void LiveEngine::setValue (int paramIndex, float value)
{
    if (uiSet != nullptr && juce::isPositiveAndBelow (paramIndex, (int) uiSet->values.size()))
        uiSet->values[(size_t) paramIndex].store (value);
}

juce::String LiveEngine::getValuesAsString() const
{
    juce::StringArray parts;

    if (uiSet != nullptr)
        for (size_t i = 0; i < uiSet->values.size(); ++i)
            parts.add (juce::String (uiSet->program->params[i].id) + "=" + juce::String (uiSet->values[i].load(), 6));

    return parts.joinIntoString (";");
}

void LiveEngine::setValuesFromString (const juce::String& text)
{
    restoredValues.clear();

    for (const auto& part : juce::StringArray::fromTokens (text, ";", ""))
        if (part.contains ("="))
            restoredValues.set (part.upToFirstOccurrenceOf ("=", false, false), part.fromFirstOccurrenceOf ("=", false, false));
}

void LiveEngine::setControllerMap (std::vector<std::pair<int, std::string>> map)
{
    hasControllerMap.store (! map.empty());

    {
        const juce::SpinLock::ScopedLockType lock (controllerLock);
        controllerMap.swap (map);
    }
    // die alte Liste wird hier, im Message-Thread, freigegeben
}

void LiveEngine::handleController (int cc, float value01)
{
    if (audioSet == nullptr || ! hasControllerMap.load (std::memory_order_relaxed))
        return;

    // Wird die Liste gerade geaendert, entfaellt dieser eine Controller-Wert
    const juce::SpinLock::ScopedTryLockType lock (controllerLock);

    if (! lock.isLocked())
        return;

    const auto& params = audioSet->program->params;

    for (const auto& [mappedCc, id] : controllerMap)
    {
        if (mappedCc != cc)
            continue;

        for (size_t i = 0; i < params.size() && i < audioSet->values.size(); ++i)
        {
            const auto& p = params[i];

            if (p.id == id)
                audioSet->values[i].store (p.logScale ? p.min * std::pow (p.max / p.min, value01)
                                                      : p.min + value01 * (p.max - p.min));
        }
    }
}

//==============================================================================
void LiveEngine::collectRetired()
{
    delete retired.exchange (nullptr);
}

void LiveEngine::prepare (double newSampleRate)
{
    // Laeuft nie gleichzeitig mit beginBlock()
    sampleRate.store (newSampleRate);

    if (audioSet != nullptr && ! juce::approximatelyEqual (audioSet->sampleRate, newSampleRate))
    {
        for (auto& voice : audioSet->voices)
            voice->prepare (newSampleRate);

        audioSet->sampleRate = newSampleRate;
    }
}

LiveVoiceSet* LiveEngine::beginBlock()
{
    // Nur uebernehmen, wenn der Platz fuer den ausgemusterten Satz frei ist -
    // geloescht wird ausschliesslich im Message-Thread.
    if (pending.load (std::memory_order_relaxed) != nullptr && retired.load (std::memory_order_relaxed) == nullptr)
    {
        if (auto* next = pending.exchange (nullptr))
        {
            retired.store (audioSet);
            audioSet = next;

            // Wurde mit einer anderen Abtastrate vorbereitet (selten: Wechsel waehrend des Uebersetzens)
            if (const auto rate = sampleRate.load(); ! juce::approximatelyEqual (audioSet->sampleRate, rate))
            {
                for (auto& voice : audioSet->voices)
                    voice->prepare (rate);

                audioSet->sampleRate = rate;
            }
        }
    }

    return audioSet;
}

} // namespace pms
