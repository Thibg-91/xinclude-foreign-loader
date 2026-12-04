#pragma once
// Validation XSD d'un document complet (utilisée par les deux variantes).

#include <libxml/tree.h>
#include <string>

namespace xfl {

/// Les erreurs passent par le handler structuré actif (voir Diagnostics).
bool validateWithSchema(xmlDoc* doc, const std::string& schemaPath);

} // namespace xfl
