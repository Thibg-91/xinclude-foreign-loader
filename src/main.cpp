#include "config_loader.hpp"

#include <libxml/parser.h>

#include <iostream>
#include <string>

namespace {

void usage(const char* argv0) {
    std::cerr << "usage : " << argv0
              << " --schema <fichier.xsd> [--no-xinclude-nodes] [--dump] <main.xml>\n";
}

void printConfig(const xfl::Config& cfg) {
    std::cout << "Config '" << cfg.name << "' chargée"
              << " (" << cfg.xincludeSubstitutions << " xi:include résolus au 1er niveau, "
              << cfg.xincludeMarkersSkipped << " marqueurs XINCLUDE_START/END ignorés)\n";
    if (cfg.provenanceFixes >= 0)
        std::cout << "  provenance : " << cfg.provenanceFixes << " xml:base ajoutés par la passe de correction\n";
    else
        std::cout << "  provenance : passe désactivée (--no-xinclude-nodes), fichiers potentiellement faux\n";

    std::cout << "  services (format principal, validé XSD) :\n";
    for (const auto& s : cfg.services)
        std::cout << "    - " << s.name << ":" << s.port << "   @ " << s.where.str() << "\n";

    std::cout << "  plugins (format legacy, loader dédié) :\n";
    for (const auto& p : cfg.plugins) {
        std::cout << "    - plugin '" << p.id << "'   @ " << p.where.str() << "\n";
        for (const auto& prm : p.params)
            std::cout << "        param " << prm.key << " = " << prm.value
                      << "   @ " << prm.where.str() << "\n";
        for (const auto& r : p.resources)
            std::cout << "        resource " << r.href << " -> " << r.resolved
                      << "   @ " << r.where.str() << "\n";
    }
}

} // namespace

int main(int argc, char** argv) {
    xfl::LoadOptions opts;
    std::string input;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--schema" && i + 1 < argc)      opts.schemaPath = argv[++i];
        else if (a == "--no-xinclude-nodes")      opts.keepXIncludeMarkers = false;
        else if (a == "--dump")                   opts.dumpMergedTree = true;
        else if (a == "-h" || a == "--help")      { usage(argv[0]); return 0; }
        else if (!a.empty() && a[0] != '-')       input = a;
        else                                      { usage(argv[0]); return 2; }
    }
    if (input.empty() || opts.schemaPath.empty()) { usage(argv[0]); return 2; }

    xmlInitParser();
    xfl::Diagnostics diag;
    auto cfg = xfl::loadConfig(input, opts, diag);

    diag.print(std::cerr);
    if (cfg && !diag.hasErrors()) printConfig(*cfg);

    xmlCleanupParser();
    return (cfg && !diag.hasErrors()) ? 0 : 1;
}
