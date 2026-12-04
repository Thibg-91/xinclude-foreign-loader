#include "resolver.hpp"
#include "location.hpp"
#include "provenance.hpp"
#include "schema.hpp"
#include "xml_raii.hpp"

#include <libxml/parser.h>
#include <libxml/xinclude.h>

#include <deque>
#include <vector>

namespace xfl {

namespace {

constexpr const char* kMainNs = "urn:demo:config";
constexpr const char* kXi2001 = "http://www.w3.org/2001/XInclude";
constexpr const char* kXi2003 = "http://www.w3.org/2003/XInclude";

bool isXInclude(const xmlNode* n) {
    return n->type == XML_ELEMENT_NODE && hasName(n, "include") &&
           (inNamespace(n, kXi2001) || inNamespace(n, kXi2003));
}

// Collecte d'abord, modifie ensuite : on ne touche pas à l'arbre en le parcourant.
void collectIncludes(xmlNode* parent, std::deque<xmlNode*>& out) {
    for (xmlNode* c = parent->children; c; c = c->next) {
        if (c->type != XML_ELEMENT_NODE) continue;
        if (isXInclude(c)) { out.push_back(c); continue; }
        collectIncludes(c, out);
    }
}

// LE point de routage : c'est l'endroit du xi:include qui choisit le loader.
// Le XSD garantit qu'un xi:include n'apparaît dans <plugins> que là où il
// est autorisé.
bool isForeignInclude(const xmlNode* inc) {
    const xmlNode* p = inc->parent;
    return p && p->type == XML_ELEMENT_NODE && hasName(p, "plugins") && inNamespace(p, kMainNs);
}

struct Target {
    std::string href;      // tel qu'écrit dans le xi:include
    std::string resolved;  // URI résolu par rapport au fichier qui contient le xi:include
    std::string path;      // chemin local à ouvrir
};

Target targetOf(const xmlNode* inc) {
    Target t;
    t.href = attr(inc, "href").value_or("");
    t.resolved = resolveHref(inc, t.href);
    t.path = toLocalPath(t.resolved);
    return t;
}

// Remplace le xi:include par une copie de la racine du document chargé.
// xml:base explicite = href : composé avec la base du parent, il désigne
// exactement le fichier chargé, même s'il est dans le même dossier.
xmlNode* graft(xmlNode* inc, xmlDoc* sub, const std::string& href) {
    xmlNode* root = xmlDocGetRootElement(sub);
    if (!root) return nullptr;
    xmlNode* copy = xmlDocCopyNode(root, inc->doc, 1);
    if (!copy) return nullptr;
    xmlNodeSetBase(copy, reinterpret_cast<const xmlChar*>(href.c_str()));
    xmlFreeNode(xmlReplaceNode(inc, copy));
    return copy;
}

class Resolver {
public:
    Resolver(const std::string& schema, int opts, Diagnostics& diag, ResolveStats& stats)
        : schema_(schema), opts_(opts), diag_(diag), stats_(stats) {}

    bool run(xmlDoc* doc) {
        std::deque<xmlNode*> queue;
        collectIncludes(reinterpret_cast<xmlNode*>(doc), queue);

        bool ok = true;
        while (!queue.empty()) {
            xmlNode* inc = queue.front();
            queue.pop_front();
            ok = (isForeignInclude(inc) ? loadForeign(inc) : loadDataset(inc, queue)) && ok;
        }
        return ok;
    }

private:
    // Format principal : validé seul, puis ses propres xi:include sont résolus.
    bool loadDataset(xmlNode* inc, std::deque<xmlNode*>& queue) {
        const Target t = targetOf(inc);
        DocPtr sub(xmlReadFile(t.path.c_str(), nullptr, opts_));
        if (!sub) {
            diag_.error("dataset", locate(inc),
                        "could not load this dataset <" + t.resolved + "> as <" + t.path + ">");
            return false;
        }
        // Le fichier est un document à part : err->file est juste ici.
        if (!validateWithSchema(sub.get(), schema_)) return false;

        xmlNode* copy = graft(inc, sub.get(), t.href);
        if (!copy) return false;
        ++stats_.datasets;
        collectIncludes(copy, queue);  // datasets imbriqués
        return true;
    }

    // Format étranger : jamais validé par XSD. Ses includes imbriqués sont dans
    // le même formalisme, XInclude de libxml2 suffit.
    bool loadForeign(xmlNode* inc) {
        const Target t = targetOf(inc);
        DocPtr sub(xmlReadFile(t.path.c_str(), nullptr, opts_));
        if (!sub) {
            diag_.error("foreign", locate(inc),
                        "impossible de charger <" + t.resolved + "> as <" + t.path + ">");
            return false;
        }
        if (xmlXIncludeProcessFlags(sub.get(), opts_) < 0) return false;
        // Même piège qu'en variante A pour les includes imbriqués du même dossier.
        fixIncludeProvenance(sub.get(), opts_);

        if (!graft(inc, sub.get(), t.href)) return false;
        ++stats_.foreign;
        return true;
    }

    const std::string& schema_;
    int opts_;
    Diagnostics& diag_;
    ResolveStats& stats_;
};

} // namespace

bool resolveIncludes(xmlDoc* doc, const std::string& schemaPath, int parseOptions,
                     Diagnostics& diag, ResolveStats& stats) {
    return Resolver(schemaPath, parseOptions, diag, stats).run(doc);
}

} // namespace xfl
