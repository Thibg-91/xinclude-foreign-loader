cmake_minimum_required(VERSION 3.16)
project(xinclude_foreign_loader LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Fourni par le système (apt/brew) ou par Conan (CMakeDeps) : même cible.
find_package(LibXml2 REQUIRED)

add_executable(xidemo
    src/main.cpp
    src/location.cpp
    src/diagnostics.cpp
    src/legacy_loader.cpp
    src/config_loader.cpp
    src/provenance.cpp
)
target_link_libraries(xidemo PRIVATE LibXml2::LibXml2)

if(MSVC)
    target_compile_options(xidemo PRIVATE /W4 /utf-8)
else()
    target_compile_options(xidemo PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# Tests : chaque scénario vérifie le code de retour ET la sortie attendue.
# Ils tournent depuis la racine du dépôt pour avoir des chemins lisibles.
# ---------------------------------------------------------------------------
enable_testing()

function(xidemo_case name)
    cmake_parse_arguments(C "" "EXIT;SCHEMA;INPUT" "ARGS;EXPECT" ${ARGN})
    string(REPLACE ";" "@@" expects "${C_EXPECT}")
    string(REPLACE ";" "@@" extra "${C_ARGS}")
    add_test(NAME ${name}
        COMMAND ${CMAKE_COMMAND}
            -DEXE=$<TARGET_FILE:xidemo>
            -DSCHEMA=${C_SCHEMA}
            -DINPUT=${C_INPUT}
            -DEXPECT_EXIT=${C_EXIT}
            "-DEXTRA=${extra}"
            "-DEXPECT=${expects}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_case.cmake
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endfunction()

# 1. Cas nominal : fragments principaux validés, plugins legacy imbriqués,
#    includes dans le même dossier correctement attribués.
xidemo_case(ok EXIT 0 SCHEMA schemas/config.xsd INPUT data/ok/main.xml EXPECT
    "plugin 'cache'   @ data/ok/legacy/cache.xml:3"
    "param log-level = info   @ data/ok/legacy/common/defaults.xml:4"
    "param max-entries = 10000   @ data/ok/legacy/cache-tuning.xml:4"
    "resource banner.txt -> data/ok/legacy/common/banner.txt"
    "db:5432   @ data/ok/fragments/service-db.xml:2"
    "cache:6379   @ data/ok/service-cache.xml:3")

# 2. Erreur dans un fichier legacy inclus en 2e niveau : bon fichier, bonne ligne
xidemo_case(legacy_error EXIT 1 SCHEMA schemas/config.xsd INPUT data/legacy-error/main.xml EXPECT
    "\\[legacy\\] data/legacy-error/legacy/bad-params.xml:8: <param> sans attribut 'key'")

# 3. Erreur XSD dans un fragment inclus : libxml2 se trompe de fichier, on corrige
xidemo_case(xsd_error EXIT 1 SCHEMA schemas/config.xsd INPUT data/xsd-error/main.xml EXPECT
    "\\[xsd\\] data/xsd-error/fragments/service-bad.xml:6:"
    "libxml2 annonçait : data/xsd-error/main.xml:6")

# 4. Piège : ##other rejette le contenu legacy sans namespace
xidemo_case(pitfall_other EXIT 1 SCHEMA schemas/config_pitfall_other.xsd INPUT data/ok/main.xml EXPECT
    "Element 'legacy-plugin': This element is not expected")

# 5. Piège : sans marqueurs XInclude, xml:base seul attribue l'erreur
#    au fichier PARENT quand l'inclus est dans le même dossier.
xidemo_case(pitfall_no_markers EXIT 1 SCHEMA schemas/config.xsd INPUT data/legacy-error/main.xml
    ARGS --no-xinclude-nodes
    EXPECT "\\[legacy\\] data/legacy-error/legacy/broken.xml:8:")
