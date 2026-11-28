cmake_minimum_required(VERSION 3.22)

project(PhysModSynth VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)                      # fuer IntelliSense / clangd in VS Code
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # keine VC-Runtime-DLLs noetig
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

option(PMS_COPY_PLUGIN_AFTER_BUILD "VST3 nach dem Build in den VST3-Ordner des Benutzers kopieren" ON)
option(PMS_BUILD_TESTS "Offline-Test der Resonatoren bauen" ON)

# ==============================================================================
# Abhaengigkeiten - werden beim ersten Konfigurieren automatisch geladen.
# Fuer ein Update einfach die Versionsangabe aendern.
# ==============================================================================
include(FetchContent)

FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.5
    GIT_SHALLOW    ON)

# GUI-Bibliothek (BSD-3): Layout per XML/WYSIWYG-Editor, Knoepfe, Plots, Pegelanzeige
FetchContent_Declare(foleys_gui_magic
    GIT_REPOSITORY https://github.com/ffAudio/foleys_gui_magic.git
    GIT_TAG        d53d998e2bc3fb3ca394f1ee5b0c2f3886a67331   # main, 2026-08-15
    SOURCE_SUBDIR  modules)                                    # nur das Modul, keine Beispiele

FetchContent_MakeAvailable(JUCE foleys_gui_magic)

include(cmake/Resonators.cmake)

# ==============================================================================
# Plugin
# ==============================================================================
if (WIN32)
    # Benutzer-VST3-Ordner: keine Admin-Rechte noetig, wird von Cubase gescannt
    file(TO_CMAKE_PATH "$ENV{LOCALAPPDATA}/Programs/Common/VST3" PMS_VST3_DIR)
elseif (APPLE)
    set(PMS_VST3_DIR "$ENV{HOME}/Library/Audio/Plug-Ins/VST3")
else ()
    set(PMS_VST3_DIR "$ENV{HOME}/.vst3")
endif ()

juce_add_plugin(PhysModSynth
    PRODUCT_NAME                "PhysModSynth"
    COMPANY_NAME                "Linus"
    BUNDLE_ID                   "ch.linus.physmodsynth"
    PLUGIN_MANUFACTURER_CODE    Lnus          # 4 Zeichen, mind. ein Grossbuchstabe
    PLUGIN_CODE                 Pms1          # 4 Zeichen, eindeutig pro Plugin - nach Veroeffentlichung nie aendern
    FORMATS                     VST3 Standalone
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES             Instrument Synth
    COPY_PLUGIN_AFTER_BUILD     ${PMS_COPY_PLUGIN_AFTER_BUILD}
    VST3_COPY_DIR               "${PMS_VST3_DIR}")

target_sources(PhysModSynth PRIVATE
    source/Language.cpp
    source/Parameters.cpp
    source/PluginProcessor.cpp
    source/live/LiveFaust.cpp
    source/presets/PresetManager.cpp
    source/synth/Body.cpp
    source/synth/Effects.cpp
    source/synth/ResonatorVoice.cpp
    source/synth/SynthEngine.cpp
    source/ui/BodyFileButton.cpp
    source/ui/FaustCodeView.cpp
    source/ui/FaustDiagramView.cpp
    source/ui/LanguageBox.cpp
    source/ui/MidiLearn.cpp
    source/ui/PresetBar.cpp
    source/ui/ResonatorPanel.cpp
    source/ui/ResonatorView.cpp)

target_include_directories(PhysModSynth PRIVATE source)

# ------------------------------------------------------------------------------
# Resonatoren: dsp/<Name>.dsp  ->  waehlbares Modell im Plugin.
# Neue Modelle immer HINTEN anhaengen (die Position ist der Wert des
# Host-Parameters "Resonator" und steckt in gespeicherter DAW-Automation).
# ------------------------------------------------------------------------------
pms_add_resonators(PhysModSynth
    String
    Tube
    Modal
    Flute
    Sax
    Violin
    Brass)

# ------------------------------------------------------------------------------
# Einkompilierte Ressourcen: GUI-Layout, Werks-Presets und Faust-Quelltexte
# ------------------------------------------------------------------------------
file(GLOB PMS_FACTORY_PRESETS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/presets/*.pmpreset")

# Faust-Quelltexte fuer die Code-Anzeige im GUI (ui/FaustCodeView)
file(GLOB PMS_FAUST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/dsp/*.dsp"
    "${CMAKE_CURRENT_SOURCE_DIR}/dsp/*.lib")

juce_add_binary_data(PhysModSynthData SOURCES
    resources/magic.xml
    resources/lang/de.txt
    ${PMS_FACTORY_PRESETS}
    ${PMS_FAUST_SOURCES})

target_compile_definitions(PhysModSynth PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    FOLEYS_ENABLE_OPEN_GL_CONTEXT=0
    FOLEYS_ENABLE_BINARY_DATA=1
    # GUI-Editor (Fenster "Toolbox" neben dem Plugin) nur im Debug-Build
    FOLEYS_SHOW_GUI_EDITOR_PALLETTE=$<IF:$<CONFIG:Debug>,1,0>)

target_link_libraries(PhysModSynth
    PRIVATE
        PhysModSynthData
        foleys::foleys_gui_magic
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_extra
        juce::juce_cryptography
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ------------------------------------------------------------------------------
# Live-Modell: Faust-Code im laufenden Plugin uebersetzen (libfaust mit LLVM).
# Braucht eine Faust-Installation. faust.dll wird erst beim ersten Gebrauch geladen
# (/DELAYLOAD) - fehlt sie spaeter, laeuft das Plugin trotzdem, nur ohne Live-Modell.
# ------------------------------------------------------------------------------
option(PMS_FAUST_LIVE "Live-Modell: Faust-Code zur Laufzeit uebersetzen (braucht eine Faust-Installation)" ON)

set(PMS_FAUST_LIVE_ENABLED OFF)
if (PMS_FAUST_LIVE AND WIN32 AND FAUST_EXECUTABLE)
    get_filename_component(PMS_FAUST_ROOT "${FAUST_EXECUTABLE}" DIRECTORY)
    get_filename_component(PMS_FAUST_ROOT "${PMS_FAUST_ROOT}" DIRECTORY)

    if (EXISTS "${PMS_FAUST_ROOT}/lib/faust.lib" AND EXISTS "${PMS_FAUST_ROOT}/include/faust/dsp/llvm-dsp-c.h")
        set(PMS_FAUST_LIVE_ENABLED ON)
        target_compile_definitions(PhysModSynth PUBLIC PMS_FAUST_LIVE=1 "PMS_FAUST_ROOT=\"${PMS_FAUST_ROOT}\"")
        # Vorschlag fuer "Speichern als..." im Faust-Code-Fenster
        target_compile_definitions(PhysModSynth PRIVATE "PMS_DSP_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/dsp\"")
        target_include_directories(PhysModSynth PRIVATE "${PMS_FAUST_ROOT}/include")
        target_link_libraries(PhysModSynth PUBLIC "${PMS_FAUST_ROOT}/lib/faust.lib" delayimp)
        target_link_options(PhysModSynth PUBLIC /DELAYLOAD:faust.dll)
    endif ()
endif ()
message(STATUS "Live-Modell (Faust zur Laufzeit): ${PMS_FAUST_LIVE_ENABLED}")

# ==============================================================================
# Tests - laufen ohne DAW und ohne Audio-Hardware:  ctest --preset default
# ==============================================================================
if (PMS_BUILD_TESTS)
    enable_testing()

    # 1. Nur die DSP-Schicht (ohne JUCE): Stabilitaet, Pegel und Stimmung jedes Modells
    add_executable(ResonatorTest tests/RenderTest.cpp)
    pms_add_resonators(ResonatorTest String Tube Modal Flute Sax Violin Brass)
    add_test(NAME Resonators COMMAND ResonatorTest)

    # 2. Das ganze Plugin: MIDI/MPE hinein, Audio heraus, Presets, DAW-Zustand
    #    Linkt gegen den gemeinsamen Plugin-Code und uebernimmt dessen Include-Pfade und Defines.
    add_executable(PluginTest tests/PluginTest.cpp)
    target_link_libraries(PluginTest PRIVATE PhysModSynth)
    target_include_directories(PluginTest PRIVATE $<TARGET_PROPERTY:PhysModSynth,INCLUDE_DIRECTORIES>)
    target_compile_definitions(PluginTest PRIVATE $<TARGET_PROPERTY:PhysModSynth,COMPILE_DEFINITIONS>)
    target_compile_definitions(PluginTest PRIVATE PMS_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME Plugin COMMAND PluginTest)
endif ()

# ==============================================================================
# Versuch "Faust live": .dsp-Code zur Laufzeit uebersetzen (libfaust / faust.dll).
# Nur ein Messprogramm - das Plugin selbst haengt (noch) nicht von libfaust ab.
#   cmake --preset default -DPMS_FAUST_LIVE_PROBE=ON
# ==============================================================================
option(PMS_FAUST_LIVE_PROBE "Messprogramm fuer Faust-Uebersetzung zur Laufzeit bauen (braucht eine Faust-Installation)" OFF)

if (PMS_FAUST_LIVE_PROBE)
    if (NOT FAUST_EXECUTABLE)
        message(FATAL_ERROR "PMS_FAUST_LIVE_PROBE braucht eine Faust-Installation (faust.exe nicht gefunden)")
    endif ()

    get_filename_component(PMS_FAUST_ROOT "${FAUST_EXECUTABLE}" DIRECTORY)
    get_filename_component(PMS_FAUST_ROOT "${PMS_FAUST_ROOT}" DIRECTORY)

    add_executable(FaustLiveProbe tests/FaustLiveProbe.cpp)
    pms_add_resonators(FaustLiveProbe String Tube Modal Flute Sax Violin Brass)
    target_include_directories(FaustLiveProbe PRIVATE "${PMS_FAUST_ROOT}/include")
    target_link_libraries(FaustLiveProbe PRIVATE "${PMS_FAUST_ROOT}/lib/faust.lib")
    target_compile_definitions(FaustLiveProbe PRIVATE PMS_PROBE_LLVM)

    add_custom_command(TARGET FaustLiveProbe POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${PMS_FAUST_ROOT}/lib/faust.dll" "$<TARGET_FILE_DIR:FaustLiveProbe>"
        VERBATIM)
endif ()
