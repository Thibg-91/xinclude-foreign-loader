#pragma once
// Correction de la provenance après XInclude.
//
// PROBLÈME (constaté sur libxml2 2.9.14 et 2.14.x) :
//   XInclude ne pose xml:base sur une racine incluse que si le chemin
//   relatif contient un '/'. Un fichier inclus depuis le MÊME dossier
//   ("bad-params.xml") ne reçoit donc pas de xml:base. Pour résoudre des
//   chemins relatifs c'est sans conséquence (même dossier = même base),
//   mais on perd le NOM du fichier d'origine : xmlNodeGetBase() renvoie
//   celui du fichier parent, et les messages d'erreur pointent au mauvais
//   endroit. Les marqueurs des includes imbriqués perdent aussi leur
//   attribut href lors de la copie (xmlStaticCopyNode ne copie les
//   attributs que des éléments).
//
// SOLUTION :
//   Les marqueurs XML_XINCLUDE_START / XML_XINCLUDE_END, eux, sont bien
//   présents à tous les niveaux et dans l'ordre du document. On relit donc
//   chaque fichier (sans XInclude) pour lister ses xi:include dans l'ordre :
//   le k-ième START rencontré dans le contenu du fichier F correspond au
//   k-ième xi:include de F. On en déduit le fichier exact de chaque nœud
//   et on pose un xml:base explicite là où libxml2 ne l'a pas fait.
//
// Prérequis : ne PAS utiliser XML_PARSE_NOXINCNODE.
// Limite : un xi:fallback activé est attribué au fichier qui le contient
//   (cible illisible) ; les xi:include situés DANS un xi:fallback ne sont
//   pas suivis.

#include <libxml/tree.h>

namespace xfl {

/// Renvoie le nombre de xml:base ajoutés ou corrigés.
int fixIncludeProvenance(xmlDoc* doc, int parseOptions);

} // namespace xfl
