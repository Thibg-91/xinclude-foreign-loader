#include "diagnostics.hpp"

#include <libxml/globals.h>
#include <libxml/tree.h>

namespace xfl {

namespace {

const char* originOf(int domain) {
    switch (domain) {
        case XML_FROM_PARSER:   return "parser";
        case XML_FROM_IO:       return "io";
        case XML_FROM_XINCLUDE: return "xinclude";
        case XML_FROM_SCHEMASV: return "xsd";
        case XML_FROM_SCHEMASP: return "xsd-schema";
        default:                return "libxml2";
    }
}

std::string trimmed(const char* msg) {
    std::string s = msg ? msg : "";
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' '))
        s.pop_back();
    return s;
}

} // namespace

void Diagnostics::error(std::string origin, Location where, std::string message) {
    items_.push_back({Severity::Error, std::move(origin), std::move(where), {}, std::move(message)});
}

void Diagnostics::warning(std::string origin, Location where, std::string message) {
    items_.push_back({Severity::Warning, std::move(origin), std::move(where), {}, std::move(message)});
}

bool Diagnostics::hasErrors() const {
    for (const auto& d : items_)
        if (d.severity == Severity::Error) return true;
    return false;
}

void Diagnostics::print(std::ostream& os) const {
    for (const auto& d : items_) {
        os << (d.severity == Severity::Error ? "erreur " : "avertissement ")
           << "[" << d.origin << "] " << d.where.str() << ": " << d.message << "\n";
        if (!d.rawWhere.empty())
            os << "    (libxml2 annonçait : " << d.rawWhere << ")\n";
    }
}

void Diagnostics::onLibxmlError(void* ctx, XmlErrorArg err) {
    if (!ctx || !err) return;
    auto& self = *static_cast<Diagnostics*>(ctx);

    Diagnostic d;
    d.severity = (err->level == XML_ERR_WARNING) ? Severity::Warning : Severity::Error;
    d.origin   = originOf(err->domain);
    d.message  = trimmed(err->message);

    Location raw{err->file ? err->file : "", err->line};

    // Les erreurs de validation XSD portent le nœud fautif : c'est lui,
    // et non err->file, qui donne le vrai fichier après fusion XInclude.
    const auto* node = static_cast<const xmlNode*>(err->node);
    if (node && (node->type == XML_ELEMENT_NODE || node->type == XML_ATTRIBUTE_NODE)) {
        d.where = locate(node);
        if (d.where.str() != raw.str()) d.rawWhere = raw.str();
    } else {
        d.where = raw;
    }
    self.items_.push_back(std::move(d));
}

Diagnostics::LibxmlCapture::LibxmlCapture(Diagnostics& d)
    : prevFunc_(xmlStructuredError), prevCtx_(xmlStructuredErrorContext) {
    xmlSetStructuredErrorFunc(&d, &Diagnostics::onLibxmlError);
}

Diagnostics::LibxmlCapture::~LibxmlCapture() {
    xmlSetStructuredErrorFunc(prevCtx_, prevFunc_);
}

} // namespace xfl
