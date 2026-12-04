#include "location.hpp"
#include "xml_raii.hpp"

#include <libxml/uri.h>

#include <cctype>

namespace xfl {

std::string Location::str() const {
    if (file.empty()) return "<inconnu>";
    return line > 0 ? file + ":" + std::to_string(line) : file;
}

Location locate(const xmlNode* node) {
    if (!node) return {};
    // Pour un attribut, on localise son élément porteur.
    if (node->type == XML_ATTRIBUTE_NODE && node->parent) node = node->parent;

    Location loc;
    loc.file = takeString(xmlNodeGetBase(node->doc, node));
    loc.line = xmlGetLineNo(node);
    return loc;
}

std::string resolveHref(const xmlNode* node, const std::string& href) {
    std::string base = takeString(xmlNodeGetBase(node->doc, node));
    xmlChar* uri = xmlBuildURI(reinterpret_cast<const xmlChar*>(href.c_str()),
                               reinterpret_cast<const xmlChar*>(base.c_str()));
    return uri ? takeString(uri) : href;
}

std::string toLocalPath(const std::string& uri) {
    std::string s = uri;
    if (s.rfind("file://", 0) == 0) s.erase(0, 7);
    if (s.find('%') != std::string::npos) {
        if (char* un = xmlURIUnescapeString(s.c_str(), 0, nullptr)) {
            s = un;
            xmlFree(un);
        }
    }
    if (s.size() >= 3 && s[0] == '/' && std::isalpha(static_cast<unsigned char>(s[1])) && s[2] == ':')
        s.erase(0, 1);
    return s;
}

} // namespace xfl
