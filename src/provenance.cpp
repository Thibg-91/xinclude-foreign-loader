#include "provenance.hpp"
#include "diagnostics.hpp"  // XmlErrorArg
#include "xml_raii.hpp"

#include <libxml/parser.h>
#include <libxml/uri.h>
#include <libxml/xmlerror.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace xfl {

namespace {

constexpr const char* kXi2001 = "http://www.w3.org/2001/XInclude";
constexpr const char* kXi2003 = "http://www.w3.org/2003/XInclude";

bool isXInclude(const xmlNode* n) {
    return n->type == XML_ELEMENT_NODE && hasName(n, "include") &&
           (inNamespace(n, kXi2001) || inNamespace(n, kXi2003));
}

void collectIncludes(const xmlNode* parent, std::vector<std::string>& out) {
    for (const xmlNode* c = parent->children; c; c = c->next) {
        if (c->type != XML_ELEMENT_NODE) continue;
        if (isXInclude(c)) {
            out.push_back(attr(c, "href").value_or(""));
            continue;  // on ne descend pas dans xi:fallback
        }
        collectIncludes(c, out);
    }
}

// Pendant la relecture, on ne veut pas polluer les diagnostics.
void silence(void*, XmlErrorArg) {}

class IncludeIndex {
public:
    explicit IncludeIndex(int parseOptions) : opts_(parseOptions) {}

    /// xi:include du fichier, dans l'ordre du document ; nullopt si illisible.
    const std::optional<std::vector<std::string>>& of(const std::string& file) {
        auto it = cache_.find(file);
        if (it != cache_.end()) return it->second;

        xmlStructuredErrorFunc prevFunc = xmlStructuredError;
        void* prevCtx = xmlStructuredErrorContext;
        xmlSetStructuredErrorFunc(nullptr, &silence);
        DocPtr d(xmlReadFile(file.c_str(), nullptr, opts_));
        xmlSetStructuredErrorFunc(prevCtx, prevFunc);

        std::optional<std::vector<std::string>> result;
        if (d) {
            result.emplace();
            collectIncludes(reinterpret_cast<xmlNode*>(d.get()), *result);
        }
        return cache_.emplace(file, std::move(result)).first->second;
    }

private:
    int opts_;
    std::map<std::string, std::optional<std::vector<std::string>>> cache_;
};

struct Frame {
    std::string file;
    std::vector<std::string> hrefs;
    std::size_t next = 0;
};

std::string resolve(const std::string& href, const std::string& base) {
    xmlChar* uri = xmlBuildURI(reinterpret_cast<const xmlChar*>(href.c_str()),
                               reinterpret_cast<const xmlChar*>(base.c_str()));
    return uri ? takeString(uri) : href;
}

class Fixer {
public:
    Fixer(xmlDoc* doc, int opts) : doc_(doc), index_(opts) {}

    int run() {
        const std::string mainFile = doc_->URL ? reinterpret_cast<const char*>(doc_->URL) : "";
        stack_.push_back(frameFor(mainFile));
        walk(reinterpret_cast<xmlNode*>(doc_));
        return fixed_;
    }

private:
    Frame frameFor(const std::string& file) {
        const auto& hrefs = index_.of(file);
        return Frame{file, hrefs ? *hrefs : std::vector<std::string>{}, 0};
    }

    void walk(xmlNode* parent) {
        for (xmlNode* c = parent->children; c; c = c->next) {
            if (c->type == XML_XINCLUDE_START) {
                Frame& top = stack_.back();
                std::string href = top.next < top.hrefs.size() ? top.hrefs[top.next] : "";
                ++top.next;
                std::string target = href.empty() ? top.file : resolve(href, top.file);
                // Cible illisible => c'est un xi:fallback : contenu du fichier courant.
                if (!index_.of(target)) target = top.file;
                stack_.push_back(frameFor(target));
            } else if (c->type == XML_XINCLUDE_END) {
                if (stack_.size() > 1) stack_.pop_back();
            } else if (c->type == XML_ELEMENT_NODE) {
                fix(c);
                walk(c);
            }
        }
    }

    void fix(xmlNode* n) {
        const std::string& expected = stack_.back().file;
        const std::string actual = takeString(xmlNodeGetBase(doc_, n));
        if (expected.empty() || actual == expected) return;

        const std::string parentBase =
            n->parent ? takeString(xmlNodeGetBase(doc_, n->parent)) : std::string();
        xmlChar* rel = xmlBuildRelativeURI(reinterpret_cast<const xmlChar*>(expected.c_str()),
                                           reinterpret_cast<const xmlChar*>(parentBase.c_str()));
        xmlNodeSetBase(n, rel ? rel : reinterpret_cast<const xmlChar*>(expected.c_str()));
        if (rel) xmlFree(rel);
        ++fixed_;
    }

    xmlDoc* doc_;
    IncludeIndex index_;
    std::vector<Frame> stack_;
    int fixed_ = 0;
};

} // namespace

int fixIncludeProvenance(xmlDoc* doc, int parseOptions) {
    if (!doc) return 0;
    return Fixer(doc, parseOptions).run();
}

} // namespace xfl
