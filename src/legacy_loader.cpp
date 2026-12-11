#include "legacy_loader.hpp"
#include "provenance.hpp"
#include "xml_raii.hpp"

#include <libxml/parser.h>
#include <libxml/xinclude.h>

namespace xfl {

namespace {

constexpr const char* kOrigin = "legacy";

std::string nameOf(const xmlNode* n) {
    return n->name ? reinterpret_cast<const char*>(n->name) : "?";
}

// Parcourt les enfants d'un <legacy-plugin> ou d'un <params>.
bool collect(const xmlNode* parent, LegacyPlugin& out, Diagnostics& diag) {
    bool ok = true;
    for (const xmlNode* c = parent->children; c; c = c->next) {
        // Texte, commentaires, mais aussi XML_XINCLUDE_START / XML_XINCLUDE_END
        // (marqueurs laissés par XInclude sauf avec XML_PARSE_NOXINCNODE).
        if (c->type != XML_ELEMENT_NODE) continue;

        if (c->ns) {
            // Typiquement un xi:include non résolu (fichier manquant...).
            diag.error(kOrigin, locate(c),
                       "élément namespacé <" + nameOf(c) + "> inattendu dans le format legacy");
            ok = false;
        } else if (hasName(c, "param")) {
            auto key = attr(c, "key");
            auto value = attr(c, "value");
            if (!key || key->empty()) {
                diag.error(kOrigin, locate(c), "<param> sans attribut 'key'");
                ok = false;
                continue;
            }
            out.params.push_back({*key, value.value_or(""), locate(c)});
        } else if (hasName(c, "resource")) {
            auto href = attr(c, "href");
            if (!href) {
                diag.error(kOrigin, locate(c), "<resource> sans attribut 'href'");
                ok = false;
                continue;
            }
            out.resources.push_back({*href, resolveHref(c, *href), locate(c)});
        } else if (hasName(c, "params")) {
            // Groupe transparent : sert de racine aux fichiers inclus.
            ok = collect(c, out, diag) && ok;
        } else {
            diag.error(kOrigin, locate(c), "élément inconnu <" + nameOf(c) + ">");
            ok = false;
        }
    }
    return ok;
}

} // namespace

std::optional<LegacyPlugin> loadLegacyPlugin(const xmlNode* root, Diagnostics& diag) {
    if (!hasName(root, "legacy-plugin")) {
        diag.error(kOrigin, locate(root),
                   "racine <legacy-plugin> attendue, trouvé <" + nameOf(root) + ">");
        return std::nullopt;
    }

    LegacyPlugin plugin;
    plugin.where = locate(root);
    if (auto id = attr(root, "id"); id && !id->empty()) {
        plugin.id = *id;
    } else {
        diag.error(kOrigin, plugin.where, "<legacy-plugin> sans attribut 'id'");
        return std::nullopt;
    }

    if (!collect(root, plugin, diag)) return std::nullopt;
    return plugin;
}

std::optional<LegacyPlugin> loadLegacyFile(const std::string& path, int parseOptions,
                                           const Location& referencedFrom,
                                           Diagnostics& diag) {
    DocPtr doc(xmlReadFile(path.c_str(), nullptr, parseOptions));
    if (!doc) {
        diag.error(kOrigin, referencedFrom, "impossible de charger <" + path + ">");
        return std::nullopt;
    }
    // Includes imbriqués : même formalisme, pas de XSD, XInclude de libxml2 suffit.
    if (xmlXIncludeProcessFlags(doc.get(), parseOptions) < 0) return std::nullopt;
    // Document séparé : sa racine est attribuée à doc->URL, donc juste.
    // Les includes imbriqués du même dossier ont besoin de la correction.
    fixIncludeProvenance(doc.get(), parseOptions);

    const xmlNode* root = xmlDocGetRootElement(doc.get());
    if (!root) {
        diag.error(kOrigin, referencedFrom, "document vide <" + path + ">");
        return std::nullopt;
    }
    return loadLegacyPlugin(root, diag);
}

} // namespace xfl
