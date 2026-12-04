#pragma once
// Pipeline complet :
//   1. parse du document principal
//   2. xmlXIncludeProcessFlags : fusion de TOUS les includes,
//      y compris ceux imbriqués dans les fichiers legacy
//   2bis. correction de provenance (voir provenance.hpp)
//   3. validation XSD : les points d'extension (xs:any processContents="skip")
//      laissent passer le contenu legacy sans le valider
//   4. lecture du format principal
//   5. dispatch : chaque racine sans namespace est confiée au loader legacy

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

struct Config {
    std::string name;
    std::vector<Service> services;
    std::vector<LegacyPlugin> plugins;

    // Statistiques pédagogiques
    int xincludeSubstitutions = 0;
    int xincludeMarkersSkipped = 0;
    int provenanceFixes = -1;  // -1 : passe désactivée (pas de marqueurs)
};

struct LoadOptions {
    std::string schemaPath;
    bool keepXIncludeMarkers = true;  // false => XML_PARSE_NOXINCNODE
    bool dumpMergedTree = false;      // affiche l'arbre après XInclude
};

std::optional<Config> loadConfig(const std::string& path, const LoadOptions& opts,
                                 Diagnostics& diag);

} // namespace xfl
