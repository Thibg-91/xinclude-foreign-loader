#include "config_loader.hpp"
#include "provenance.hpp"
#include "resolver.hpp"
#include "schema.hpp"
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

void dump(xmlDoc* doc, const char* title) {
    std::fprintf(stdout, "----- %s -----\n", title);
    xmlDocFormatDump(stdout, doc, 1);
    std::fputs("--------------------------------\n", stdout);
    std::fflush(stdout);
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

// VARIANTE C : chaque <legacy-ref href="..."/> de <plugins> désigne un
// fichier legacy, chargé à part puis confié au loader legacy.
bool loadLegacyRefs(const xmlNode* root, int parseOptions, Config& cfg, Diagnostics& diag) {
    const xmlNode* plugins = firstChildElement(root, "plugins");
    if (!plugins) return true;

    bool ok = true;
    for (const xmlNode* c = plugins->children; c; c = c->next) {
        if (c->type != XML_ELEMENT_NODE || !hasName(c, "legacy-ref")) continue;
        // href est obligatoire (XSD) : la valeur est forcément là.
        const std::string href = attr(c, "href").value_or("");
        // Relatif au fichier qui contient le <legacy-ref> (xml:base compris).
        const std::string path = toLocalPath(resolveHref(c, href));
        if (auto plugin = loadLegacyFile(path, parseOptions, locate(c), diag)) {
            cfg.plugins.push_back(std::move(*plugin));
            ++cfg.legacyRefsLoaded;
        } else {
            ok = false;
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

    Config cfg;
    cfg.mode = opts.mode;

    if (opts.mode == Mode::MergeThenValidate) {
        // ---- VARIANTE A : XInclude de libxml2, PUIS validation de l'arbre fusionné.
        // 2. XInclude
        int xiFlags = kParseOptions;
        if (!opts.keepXIncludeMarkers) xiFlags |= XML_PARSE_NOXINCNODE;
        // On garde volontairement le "base fixup" (pas de XML_PARSE_NOBASEFIX) :
        // les xml:base posés sur les racines incluses permettent de retrouver
        // le fichier d'origine de chaque nœud.
        // -1 = au moins un include non résolu : on s'arrête là plutôt que de
        // valider un arbre qui contient encore des xi:include.
        cfg.xincludeSubstitutions = xmlXIncludeProcessFlags(doc.get(), xiFlags);
        if (cfg.xincludeSubstitutions < 0) return std::nullopt;

        // 2bis. Provenance : xml:base exact sur chaque contenu inclus
        //       (libxml2 l'omet pour les fichiers du même dossier).
        if (opts.keepXIncludeMarkers)
            cfg.provenanceFixes = fixIncludeProvenance(doc.get(), kParseOptions);

        if (opts.dumpMergedTree) dump(doc.get(), "arbre après XInclude");

        // 3. Validation XSD (points d'extension en processContents="skip")
        if (!validateWithSchema(doc.get(), opts.schemaPath)) return std::nullopt;
    } else if (opts.mode == Mode::LegacyReference) {
        // ---- VARIANTE C : XInclude pour le format principal seulement,
        //      puis validation. Les <legacy-ref> restent des éléments ordinaires.
        cfg.xincludeSubstitutions = xmlXIncludeProcessFlags(doc.get(), kParseOptions);
        if (cfg.xincludeSubstitutions < 0) return std::nullopt;
        cfg.provenanceFixes = fixIncludeProvenance(doc.get(), kParseOptions);

        if (opts.dumpMergedTree) dump(doc.get(), "arbre après XInclude (format principal)");

        if (!validateWithSchema(doc.get(), opts.schemaPath)) return std::nullopt;
    } else {
        // ---- VARIANTE B : validation AVEC les xi:include, PUIS résolution maison.
        // 2. Validation XSD : le schéma accepte l'élément xi:include là où un
        //    include est permis (voir schemas/config_unresolved.xsd).
        if (!validateWithSchema(doc.get(), opts.schemaPath)) return std::nullopt;

        // 3. Résolution : routage par parent (<plugins> -> format étranger,
        //    sinon dataset validé séparément).
        ResolveStats stats;
        const bool resolved =
            resolveIncludes(doc.get(), opts.schemaPath, kParseOptions, diag, stats);
        cfg.datasetsLoaded = stats.datasets;
        cfg.foreignLoaded = stats.foreign;
        if (!resolved) return std::nullopt;

        if (opts.dumpMergedTree) dump(doc.get(), "arbre après résolution");
    }

    // 4. Format principal (commun aux trois variantes)
    const xmlNode* root = xmlDocGetRootElement(doc.get());
    if (const xmlNode* n = firstChildElement(root, "name")) cfg.name = text(n);
    if (const xmlNode* s = firstChildElement(root, "services")) readServices(s, cfg);

    // 5. Contenu étranger -> loader legacy
    if (opts.mode == Mode::LegacyReference) {
        // Variante C : rien d'étranger dans l'arbre, on suit les références.
        if (!loadLegacyRefs(root, kParseOptions, cfg, diag)) return std::nullopt;
    } else {
        // Variantes A et B : les racines étrangères sont dans l'arbre.
        if (!dispatchForeign(root, cfg, diag)) return std::nullopt;
    }

    return cfg;
}

} // namespace xfl
