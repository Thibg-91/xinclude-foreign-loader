#pragma once
// Collecte des diagnostics : erreurs libxml2 (parser, XInclude, XSD)
// et erreurs métier des loaders, avec une localisation corrigée.

#include "location.hpp"

#include <libxml/xmlerror.h>
#include <libxml/xmlversion.h>

#include <ostream>
#include <string>
#include <vector>

namespace xfl {

// La signature du callback structuré a changé en libxml2 2.12.
#if LIBXML_VERSION >= 21200
using XmlErrorArg = const xmlError*;
#else
using XmlErrorArg = xmlErrorPtr;
#endif

enum class Severity { Warning, Error };

struct Diagnostic {
    Severity severity = Severity::Error;
    std::string origin;     // "parser", "xinclude", "xsd", "legacy", ...
    Location where;         // localisation corrigée (via xml:base)
    std::string rawWhere;   // ce que libxml2 annonçait, si différent
    std::string message;
};

class Diagnostics {
public:
    void error(std::string origin, Location where, std::string message);
    void warning(std::string origin, Location where, std::string message);

    bool hasErrors() const;
    const std::vector<Diagnostic>& items() const { return items_; }
    void print(std::ostream& os) const;

    /// Redirige les erreurs structurées de libxml2 vers ce collecteur
    /// pendant la durée de vie de l'objet, puis restaure le handler précédent.
    class LibxmlCapture {
    public:
        explicit LibxmlCapture(Diagnostics& d);
        ~LibxmlCapture();
        LibxmlCapture(const LibxmlCapture&) = delete;
        LibxmlCapture& operator=(const LibxmlCapture&) = delete;
    private:
        xmlStructuredErrorFunc prevFunc_;
        void* prevCtx_;
    };

private:
    static void onLibxmlError(void* ctx, XmlErrorArg err);
    std::vector<Diagnostic> items_;
};

} // namespace xfl
