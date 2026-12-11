#pragma once
// Loader du format "legacy" : pas de namespace, pas de XSD.
//
// Il ne reçoit PAS un fichier mais un xmlNodePtr déjà présent dans l'arbre
// principal (inséré par XInclude). Les includes imbriqués de ce format ont
// déjà été résolus par libxml2 ; le loader voit un sous-arbre complet.
// Il fait donc sa propre validation, "à la main".

#include "diagnostics.hpp"
#include "location.hpp"

#include <libxml/tree.h>
#include <optional>
#include <string>
#include <vector>

namespace xfl {

struct LegacyParam {
    std::string key;
    std::string value;
    Location where;
};

struct LegacyResource {
    std::string href;      // tel qu'écrit dans le fichier
    std::string resolved;  // résolu par rapport au fichier qui le contient
    Location where;
};

struct LegacyPlugin {
    std::string id;
    Location where;
    std::vector<LegacyParam> params;
    std::vector<LegacyResource> resources;
};

/// Charge un <legacy-plugin>. Renvoie nullopt si le contenu est invalide
/// (les erreurs sont ajoutées à `diag`).
/// C'est l'équivalent du `loadFromNode(xmlNodePtr)` de la classe mère.
std::optional<LegacyPlugin> loadLegacyPlugin(const xmlNode* root, Diagnostics& diag);

/// VARIANTE C : point d'entrée « par fichier », celui qu'avait la classe mère
/// avant le format principal. Le fichier est lu dans un document SÉPARÉ :
///   1. xmlReadFile du fichier legacy ;
///   2. XInclude de libxml2 pour ses includes imbriqués (même formalisme) ;
///   3. correction de provenance (fichiers inclus depuis le même dossier) ;
///   4. loadLegacyPlugin sur la racine.
/// `referencedFrom` sert à localiser l'erreur si le fichier est illisible.
/// Le document est libéré au retour : LegacyPlugin ne contient que des copies.
/// Si ton loader garde des xmlNodePtr, il doit aussi garder le xmlDoc vivant.
std::optional<LegacyPlugin> loadLegacyFile(const std::string& path, int parseOptions,
                                           const Location& referencedFrom,
                                           Diagnostics& diag);

} // namespace xfl
