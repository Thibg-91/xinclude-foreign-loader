#pragma once
// Petits utilitaires RAII et d'accès autour de l'API C de libxml2.

#include <libxml/tree.h>
#include <libxml/xmlschemas.h>

#include <cstring>
#include <memory>
#include <optional>
#include <string>

namespace xfl {

struct DocDeleter            { void operator()(xmlDoc* p) const { xmlFreeDoc(p); } };
struct SchemaDeleter         { void operator()(xmlSchema* p) const { xmlSchemaFree(p); } };
struct SchemaParserDeleter   { void operator()(xmlSchemaParserCtxt* p) const { xmlSchemaFreeParserCtxt(p); } };
struct SchemaValidDeleter    { void operator()(xmlSchemaValidCtxt* p) const { xmlSchemaFreeValidCtxt(p); } };

using DocPtr          = std::unique_ptr<xmlDoc, DocDeleter>;
using SchemaPtr       = std::unique_ptr<xmlSchema, SchemaDeleter>;
using SchemaParserPtr = std::unique_ptr<xmlSchemaParserCtxt, SchemaParserDeleter>;
using SchemaValidPtr  = std::unique_ptr<xmlSchemaValidCtxt, SchemaValidDeleter>;

/// Prend possession d'une chaîne allouée par libxml2 et la convertit.
inline std::string takeString(xmlChar* s) {
    if (!s) return {};
    std::string out(reinterpret_cast<const char*>(s));
    xmlFree(s);
    return out;
}

inline std::optional<std::string> attr(const xmlNode* n, const char* name) {
    xmlChar* v = xmlGetProp(n, reinterpret_cast<const xmlChar*>(name));
    if (!v) return std::nullopt;
    return takeString(v);
}

inline bool hasName(const xmlNode* n, const char* name) {
    return n && n->name && std::strcmp(reinterpret_cast<const char*>(n->name), name) == 0;
}

inline bool inNamespace(const xmlNode* n, const char* uri) {
    return n && n->ns && n->ns->href &&
           std::strcmp(reinterpret_cast<const char*>(n->ns->href), uri) == 0;
}

inline std::string text(const xmlNode* n) {
    return takeString(xmlNodeGetContent(n));
}

} // namespace xfl
