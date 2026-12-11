#pragma once
// Deux pipelines au choix (LoadOptions::mode).
//
// VARIANTE A, MergeThenValidate :
//   1. parse du document principal
//   2. xmlXIncludeProcessFlags : fusion de TOUS les includes,
//      y compris ceux imbriqués dans les fichiers legacy
//   2bis. correction de provenance (voir provenance.hpp)
//   3. validation XSD : les points d'extension (xs:any processContents="skip")
//      laissent passer le contenu legacy sans le valider
//   4. lecture du format principal
//   5. dispatch : chaque racine sans namespace est confiée au loader legacy
//
// VARIANTE B, ValidateThenResolve (validation AVANT résolution des includes) :
//   1. parse du document principal
//   2. validation XSD avec les xi:include encore présents
//   3. résolveur maison (resolver.hpp) : routage selon le parent du xi:include
//   4. et 5. identiques à la variante A
//
// VARIANTE C, LegacyReference (élément de référence dédié, pas de xi:include) :
//   1. parse du document principal
//   2. XInclude de libxml2 pour les fragments du format PRINCIPAL uniquement
//      (les <legacy-ref> ne sont pas des xi:include : XInclude n'y touche pas)
//   3. validation XSD : <legacy-ref href="..."/> est un élément typé du
//      format principal (href obligatoire, xs:anyURI)
//   4. lecture du format principal
//   5. chaque <legacy-ref> -> loadLegacyFile : document SÉPARÉ, confié au
//      loader legacy. Le contenu legacy n'entre jamais dans l'arbre principal.

#include "diagnostics.hpp"
#include "legacy_loader.hpp"
#include "location.hpp"

#include <optional>
#include <string>
#include <vector>

namespace xfl {

struct Service {
    std::string name;
    int port = 0;
    Location where;
};

enum class Mode {
    MergeThenValidate,    // variante A
    ValidateThenResolve,  // variante B
    LegacyReference,      // variante C
};

struct Config {
    std::string name;
    std::vector<Service> services;
    std::vector<LegacyPlugin> plugins;

    // Statistiques pédagogiques
    Mode mode = Mode::MergeThenValidate;
    int xincludeSubstitutions = 0;   // variante A
    int xincludeMarkersSkipped = 0;  // variante A
    int provenanceFixes = -1;        // variante A ; -1 : passe désactivée
    int datasetsLoaded = 0;          // variante B
    int foreignLoaded = 0;           // variante B
    int legacyRefsLoaded = 0;        // variante C
};

struct LoadOptions {
    Mode mode = Mode::MergeThenValidate;
    std::string schemaPath;
    bool keepXIncludeMarkers = true;  // variante A ; false => XML_PARSE_NOXINCNODE
    bool dumpMergedTree = false;      // affiche l'arbre après inclusion
};

std::optional<Config> loadConfig(const std::string& path, const LoadOptions& opts,
                                 Diagnostics& diag);

} // namespace xfl
