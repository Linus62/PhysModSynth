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
    source/Parameters.cpp
    source/PluginProcessor.cpp
    source/presets/PresetManager.cpp
    source/synth/Effects.cpp
    source/synth/ResonatorVoice.cpp
    source/synth/SynthEngine.cpp
    source/ui/FaustCodeView.cpp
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
    Sax)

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

# ==============================================================================
# Tests - laufen ohne DAW und ohne Audio-Hardware:  ctest --preset default
# ==============================================================================
if (PMS_BUILD_TESTS)
    enable_testing()

    # 1. Nur die DSP-Schicht (ohne JUCE): Stabilitaet, Pegel und Stimmung jedes Modells
    add_executable(ResonatorTest tests/RenderTest.cpp)
    pms_add_resonators(ResonatorTest String Tube Modal Flute Sax)
    add_test(NAME Resonators COMMAND ResonatorTest)

    # 2. Das ganze Plugin: MIDI/MPE hinein, Audio heraus, Presets, DAW-Zustand
    #    Linkt gegen den gemeinsamen Plugin-Code und uebernimmt dessen Include-Pfade und Defines.
    add_executable(PluginTest tests/PluginTest.cpp)
    target_link_libraries(PluginTest PRIVATE PhysModSynth)
    target_include_directories(PluginTest PRIVATE $<TARGET_PROPERTY:PhysModSynth,INCLUDE_DIRECTORIES>)
    target_compile_definitions(PluginTest PRIVATE $<TARGET_PROPERTY:PhysModSynth,COMPILE_DEFINITIONS>)
    add_test(NAME Plugin COMMAND PluginTest)
endif ()
