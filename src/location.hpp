#pragma once
// Localisation fiable d'un nœud APRÈS fusion XInclude.
//
// Après xmlXIncludeProcess, tous les nœuds appartiennent au document
// principal (node->doc). Le nom de fichier rapporté par libxml2 est donc
// celui du document principal, alors que le numéro de ligne est celui du
// fichier d'origine. La seule information fiable sur le fichier d'origine
// est l'attribut xml:base que XInclude pose sur chaque racine incluse :
// xmlNodeGetBase() remonte l'arbre et compose ces bases.

#include <libxml/tree.h>
#include <string>

namespace xfl {

struct Location {
    std::string file;
    long line = 0;
    std::string str() const;
};

/// Fichier (via xml:base) et ligne (dans ce fichier) d'un nœud.
Location locate(const xmlNode* node);

/// Résout un chemin relatif écrit dans un fichier inclus, par rapport à
/// ce fichier-là (et non au document principal).
std::string resolveHref(const xmlNode* node, const std::string& href);

/// Convertit un URI résolu en chemin local qu'on peut ouvrir :
///   - retire le préfixe "file://" ;
///   - décode les séquences %XX ;
///   - "/L:/dossier/f.xml" -> "L:/dossier/f.xml" : sous Windows, la barre
///     devant la lettre de lecteur vient d'un URI file:///L:/... .
std::string toLocalPath(const std::string& uri);

} // namespace xfl
