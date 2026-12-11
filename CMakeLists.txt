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
    src/resolver.cpp
    src/schema.cpp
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

add_executable(test_paths tests/test_paths.cpp src/location.cpp)
target_include_directories(test_paths PRIVATE src)
target_link_libraries(test_paths PRIVATE LibXml2::LibXml2)
add_test(NAME paths_to_local COMMAND test_paths)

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

# ===========================================================================
# VARIANTE A : XInclude de libxml2, puis validation de l'arbre fusionné
# ===========================================================================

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

# ===========================================================================
# VARIANTE B : validation AVEC les xi:include, puis résolution maison
# (même données, schéma config_unresolved.xsd, option --mode resolve)
# ===========================================================================

# 6. Cas nominal : mêmes résultats et mêmes localisations que la variante A
xidemo_case(resolve_ok EXIT 0 SCHEMA schemas/config_unresolved.xsd INPUT data/ok/main.xml
    ARGS --mode resolve
    EXPECT
    "variante B"
    "2 datasets, 2 fichiers étrangers"
    "param max-entries = 10000   @ data/ok/legacy/cache-tuning.xml:4"
    "param log-level = info   @ data/ok/legacy/common/defaults.xml:4"
    "cache:6379   @ data/ok/service-cache.xml:3")

# 7. Erreur dans un fichier étranger imbriqué : localisation exacte
xidemo_case(resolve_legacy_error EXIT 1 SCHEMA schemas/config_unresolved.xsd INPUT data/legacy-error/main.xml
    ARGS --mode resolve
    EXPECT "\\[legacy\\] data/legacy-error/legacy/bad-params.xml:8: <param> sans attribut 'key'")

# 8. Erreur XSD dans un dataset : validé seul, err->file est déjà juste
xidemo_case(resolve_xsd_error EXIT 1 SCHEMA schemas/config_unresolved.xsd INPUT data/xsd-error/main.xml
    ARGS --mode resolve
    EXPECT "\\[xsd\\] data/xsd-error/fragments/service-bad.xml:6:")

# 9. Fichiers introuvables : un message par loader, localisé sur le xi:include
xidemo_case(resolve_missing EXIT 1 SCHEMA schemas/config_unresolved.xsd INPUT data/missing/main.xml
    ARGS --mode resolve
    EXPECT
    "\\[dataset\\] data/missing/main.xml:7: could not load this dataset"
    "\\[foreign\\] data/missing/main.xml:10: impossible de charger")

# 10. PIÈGE : variante B avec le schéma de la variante A (##local).
#     Le xi:include est encore là pendant la validation et ##local le refuse.
xidemo_case(resolve_pitfall_local EXIT 1 SCHEMA schemas/config.xsd INPUT data/ok/main.xml
    ARGS --mode resolve
    EXPECT "Element '{http://www.w3.org/2001/XInclude}include': This element is not expected. Expected is \\( \\* \\)")

# ---------------------------------------------------------------------------
# VARIANTE B + MARQUEUR : load:format="legacy" sur le xi:include
# (prime sur la position ; permet un include legacy hors de <plugins>)
# ---------------------------------------------------------------------------

# 11. Les deux règles de routage dans le même document
xidemo_case(resolve_marker_ok EXIT 0 SCHEMA schemas/config_unresolved.xsd INPUT data/marker/main.xml
    ARGS --mode resolve
    EXPECT
    "1 datasets, 2 fichiers étrangers"
    "plugin 'cache'   @ data/ok/legacy/cache.xml:3"
    "plugin 'metrics'   @ data/ok/legacy/metrics.xml:2"
    "db:5432   @ data/ok/fragments/service-db.xml:2")

# 12. Marqueur oublié hors de <plugins> : le fichier legacy part chez le
#     loader de datasets, et le XSD ne connaît pas sa racine.
xidemo_case(resolve_marker_missing EXIT 1 SCHEMA schemas/config_unresolved.xsd INPUT data/marker/no-marker.xml
    ARGS --mode resolve
    EXPECT "\\[xsd\\] data/ok/legacy/metrics.xml:2: Element 'legacy-plugin': No matching global declaration")

# 13. Valeur de marqueur inconnue : erreur du résolveur, localisée sur le xi:include
xidemo_case(resolve_marker_invalid EXIT 1 SCHEMA schemas/config_unresolved.xsd INPUT data/marker/bad-marker.xml
    ARGS --mode resolve
    EXPECT "\\[resolver\\] data/marker/bad-marker.xml:9: valeur inconnue pour load:format")

# ===========================================================================
# VARIANTE C : élément <legacy-ref href="..."/>, document legacy séparé
# (schéma config_ref.xsd, option --mode ref)
# ===========================================================================

# 14. Cas nominal : mêmes plugins et mêmes localisations que les variantes A et B
xidemo_case(ref_ok EXIT 0 SCHEMA schemas/config_ref.xsd INPUT data/ref/main.xml
    ARGS --mode ref
    EXPECT
    "variante C"
    "2 fichiers legacy chargés via <legacy-ref>"
    "param max-entries = 10000   @ data/ok/legacy/cache-tuning.xml:4"
    "param log-level = info   @ data/ok/legacy/common/defaults.xml:4"
    "resource banner.txt -> data/ok/legacy/common/banner.txt"
    "db:5432   @ data/ok/fragments/service-db.xml:2")

# 15. Erreur dans un fichier inclus par le fichier legacy référencé
xidemo_case(ref_legacy_error EXIT 1 SCHEMA schemas/config_ref.xsd INPUT data/ref/legacy-error.xml
    ARGS --mode ref
    EXPECT "\\[legacy\\] data/legacy-error/legacy/bad-params.xml:8: <param> sans attribut 'key'")

# 16. Fichier référencé introuvable : erreur localisée sur le <legacy-ref>
xidemo_case(ref_missing EXIT 1 SCHEMA schemas/config_ref.xsd INPUT data/ref/missing.xml
    ARGS --mode ref
    EXPECT "\\[legacy\\] data/ref/missing.xml:7: impossible de charger <data/ref/legacy/absent.xml>")

# 17. Référence sans href : refusée par le XSD, avant tout chargement
xidemo_case(ref_no_href EXIT 1 SCHEMA schemas/config_ref.xsd INPUT data/ref/no-href.xml
    ARGS --mode ref
    EXPECT "\\[xsd\\] data/ref/no-href.xml:7: .*The attribute 'href' is required but missing")
