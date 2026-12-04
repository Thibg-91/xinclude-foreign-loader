#include "config_loader.hpp"
#include "provenance.hpp"
#include "xml_raii.hpp"

#include <libxml/parser.h>
#include <libxml/xinclude.h>

#include <cstdio>

namespace xfl {

namespace {

constexpr const char* kMainNs = "urn:demo:config";

// XML_PARSE_BIG_LINES : sans lui, xmlGetLineNo plafonne à 65535.
// Ces options servent aussi au parsing des fichiers inclus par XInclude.
constexpr int kParseOptions = XML_PARSE_NONET | XML_PARSE_BIG_LINES;

const xmlNode* firstChildElement(const xmlNode* parent, const char* name) {
    for (const xmlNode* c = parent->children; c; c = c->next)
        if (c->type == XML_ELEMENT_NODE && inNamespace(c, kMainNs) && hasName(c, name))
            return c;
    return nullptr;
}

bool validate(xmlDoc* doc, const std::string& schemaPath) {
    SchemaParserPtr pctxt(xmlSchemaNewParserCtxt(schemaPath.c_str()));
    if (!pctxt) return false;
    SchemaPtr schema(xmlSchemaParse(pctxt.get()));
    if (!schema) return false;
    SchemaValidPtr vctxt(xmlSchemaNewValidCtxt(schema.get()));
    if (!vctxt) return false;
    return xmlSchemaValidateDoc(vctxt.get(), doc) == 0;
}

void readServices(const xmlNode* services, Config& cfg) {
    for (const xmlNode* c = services->children; c; c = c->next) {
        if (c->type != XML_ELEMENT_NODE || !hasName(c, "service")) continue;
        // Déjà validé par le XSD : on peut lire sans re-vérifier.
        cfg.services.push_back({attr(c, "name").value_or(""),
                                std::stoi(attr(c, "port").value_or("0")),
                                locate(c)});
    }
}

// Cherche les racines étrangères (sans namespace) n'importe où dans l'arbre.
// Le XSD garantit qu'elles ne peuvent apparaître qu'aux points d'extension.
bool dispatchForeign(const xmlNode* parent, Config& cfg, Diagnostics& diag) {
    bool ok = true;
    for (const xmlNode* c = parent->children; c; c = c->next) {
        if (c->type == XML_XINCLUDE_START || c->type == XML_XINCLUDE_END) {
            ++cfg.xincludeMarkersSkipped;
            continue;
        }
        if (c->type != XML_ELEMENT_NODE) continue;

        if (c->ns == nullptr) {
            // Racine étrangère : on la confie au loader, sans descendre dedans.
            if (auto plugin = loadLegacyPlugin(c, diag))
                cfg.plugins.push_back(std::move(*plugin));
            else
                ok = false;
        } else {
            ok = dispatchForeign(c, cfg, diag) && ok;
        }
    }
    return ok;
}

} // namespace

std::optional<Config> loadConfig(const std::string& path, const LoadOptions& opts,
                                 Diagnostics& diag) {
    Diagnostics::LibxmlCapture capture(diag);

    // 1. Parse (sans XML_PARSE_XINCLUDE : on veut piloter l'étape nous-mêmes)
    DocPtr doc(xmlReadFile(path.c_str(), nullptr, kParseOptions));
    if (!doc) return std::nullopt;

    // 2. XInclude
    int xiFlags = kParseOptions;
    if (!opts.keepXIncludeMarkers) xiFlags |= XML_PARSE_NOXINCNODE;
    // On garde volontairement le "base fixup" (pas de XML_PARSE_NOBASEFIX) :
    // les xml:base posés sur les racines incluses permettent de retrouver
    // le fichier d'origine de chaque nœud.
    const int substitutions = xmlXIncludeProcessFlags(doc.get(), xiFlags);
    if (substitutions < 0) return std::nullopt;

    // 2bis. Provenance : xml:base exact sur chaque contenu inclus
    //       (libxml2 l'omet pour les fichiers du même dossier).
    int provenanceFixes = -1;
    if (opts.keepXIncludeMarkers)
        provenanceFixes = fixIncludeProvenance(doc.get(), kParseOptions);

    if (opts.dumpMergedTree) {
        std::fputs("----- arbre après XInclude -----\n", stdout);
        xmlDocFormatDump(stdout, doc.get(), 1);
        std::fputs("--------------------------------\n", stdout);
        std::fflush(stdout);
    }

    // 3. Validation XSD
    if (!validate(doc.get(), opts.schemaPath)) return std::nullopt;

    // 4. Format principal
    Config cfg;
    cfg.xincludeSubstitutions = substitutions;
    cfg.provenanceFixes = provenanceFixes;
    const xmlNode* root = xmlDocGetRootElement(doc.get());
    if (const xmlNode* n = firstChildElement(root, "name")) cfg.name = text(n);
    if (const xmlNode* s = firstChildElement(root, "services")) readServices(s, cfg);

    // 5. Contenu étranger -> loader legacy
    if (!dispatchForeign(root, cfg, diag)) return std::nullopt;

    return cfg;
}

} // namespace xfl
