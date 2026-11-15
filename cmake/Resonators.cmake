# =============================================================================
# pms_add_resonators(<target> <Name> [<Name> ...])
#
# Fuer jeden Namen wird dsp/<Name>.dsp mit Faust nach
# dsp/generated/Faust<Name>.h uebersetzt und das Modell registriert.
#
# Ist Faust nicht installiert, werden die eingecheckten Dateien in
# dsp/generated/ verwendet - das Projekt baut also auch ohne Faust.
# =============================================================================

find_program(FAUST_EXECUTABLE faust
             HINTS "$ENV{FAUST_HOME}/bin" "C:/Program Files/Faust/bin"
             DOC "Faust-Compiler (https://faust.grame.fr)")

if (FAUST_EXECUTABLE)
    message(STATUS "Faust gefunden: ${FAUST_EXECUTABLE}")
else ()
    message(STATUS "Faust NICHT gefunden - verwende vorgenerierte Dateien aus dsp/generated/")
endif ()

function(pms_add_resonators target)
    set(dsp_dir "${PROJECT_SOURCE_DIR}/dsp")
    set(gen_dir "${dsp_dir}/generated")
    set(arch    "${dsp_dir}/faust_arch.h")
    file(GLOB faust_libs CONFIGURE_DEPENDS "${dsp_dir}/*.lib")

    set(headers "")
    set(includes "")
    set(entries "")

    foreach (name IN LISTS ARGN)
        set(dsp "${dsp_dir}/${name}.dsp")
        set(out "${gen_dir}/Faust${name}.h")

        if (NOT EXISTS "${dsp}")
            message(FATAL_ERROR "Resonator '${name}': ${dsp} existiert nicht")
        endif ()

        if (FAUST_EXECUTABLE)
            add_custom_command(
                OUTPUT  "${out}"
                COMMAND "${FAUST_EXECUTABLE}" -lang cpp -single -i
                        -cn "Faust${name}" -a "${arch}" -I "${dsp_dir}"
                        -o "${out}" "${dsp}"
                DEPENDS "${dsp}" "${arch}" ${faust_libs}
                COMMENT "Faust: ${name}.dsp -> generated/Faust${name}.h"
                VERBATIM)
        elseif (NOT EXISTS "${out}")
            message(FATAL_ERROR
                "Resonator '${name}': Faust ist nicht installiert und ${out} fehlt.\n"
                "Faust installieren (https://faust.grame.fr/downloads/) und neu konfigurieren.")
        endif ()

        list(APPEND headers "${out}")
        string(APPEND includes "#include \"Faust${name}.h\"\n")
        string(APPEND entries  "        pms::FaustResonator<Faust${name}>::describe (\"${name}\"),\n")
    endforeach ()

    # Registry-Quelltext erzeugen: bindet alle Faust-Klassen ein und listet sie auf.
    set(registry "${CMAKE_CURRENT_BINARY_DIR}/ResonatorRegistry.gen.cpp")
    file(CONFIGURE OUTPUT "${registry}" @ONLY CONTENT
"// Von cmake/Resonators.cmake erzeugt - nicht von Hand aendern.
@includes@
#include \"dsp/FaustResonator.h\"

namespace pms
{
const std::vector<ResonatorType>& getResonatorTypes()
{
    static const std::vector<ResonatorType> types {
@entries@    };
    return types;
}
} // namespace pms
")

    target_sources(${target} PRIVATE "${registry}" ${headers})
    target_include_directories(${target} PRIVATE "${gen_dir}" "${PROJECT_SOURCE_DIR}/source")

    # Von Faust erzeugter Code ist nicht warnungsfrei - fuer diese eine Datei stummschalten.
    if (MSVC)
        set_source_files_properties("${registry}" PROPERTIES COMPILE_OPTIONS "/w")
    else ()
        set_source_files_properties("${registry}" PROPERTIES COMPILE_OPTIONS "-w")
    endif ()
endfunction()
