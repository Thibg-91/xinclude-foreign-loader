#pragma once
// VARIANTE B : résolveur d'includes "maison", appelé APRÈS la validation XSD.
//
// C'est l'architecture où le document principal est validé avec ses
// xi:include encore présents, puis où le code résout lui-même chaque include.
// Le résolveur choisit le loader selon l'ENDROIT où se trouve le xi:include :
//
//   marqueur load:format="legacy" (ou "dataset") sur le xi:include : il
//   prime sur la position (voir routeOf dans resolver.cpp) ;
//   sinon, parent = <plugins>  -> format étranger :
//                          parse du fichier, XInclude de libxml2 pour ses
//                          includes imbriqués (même formalisme, pas de XSD),
//                          correction de provenance, greffe dans l'arbre.
//   sinon               -> "dataset" (format principal) :
//                          parse, validation XSD du fichier seul, greffe,
//                          puis résolution de ses propres xi:include.
//
// Dans les deux cas, la racine greffée reçoit un xml:base explicite : la
// provenance reste exacte, même pour un fichier du même dossier.

#include "diagnostics.hpp"

#include <libxml/tree.h>
#include <string>

namespace xfl {

struct ResolveStats {
    int datasets = 0;
    int foreign = 0;
};

/// Remplace tous les xi:include du document par le contenu chargé.
/// Renvoie false si au moins un include n'a pas pu être résolu.
bool resolveIncludes(xmlDoc* doc, const std::string& schemaPath, int parseOptions,
                     Diagnostics& diag, ResolveStats& stats);

} // namespace xfl
