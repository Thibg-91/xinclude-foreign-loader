// Test unitaire de toLocalPath (conversion URI -> chemin local).
#include "location.hpp"

#include <iostream>
#include <string>

namespace {
int failures = 0;

void check(const std::string& in, const std::string& expected) {
    const std::string got = xfl::toLocalPath(in);
    if (got != expected) {
        std::cerr << "ÉCHEC : toLocalPath(\"" << in << "\") = \"" << got
                  << "\", attendu \"" << expected << "\"\n";
        ++failures;
    }
}
} // namespace

int main() {
    // Forme produite sous Windows par la résolution d'un URI file:///L:/...
    check("/L:/un/chemin/random.xml", "L:/un/chemin/random.xml");
    check("file:///L:/un/chemin/random.xml", "L:/un/chemin/random.xml");
    check("L:/un/chemin/random.xml", "L:/un/chemin/random.xml");
    // Espaces encodés
    check("/L:/mon%20dossier/f.xml", "L:/mon dossier/f.xml");
    // Chemins Unix et relatifs inchangés
    check("file:///home/user/f.xml", "/home/user/f.xml");
    check("/home/user/f.xml", "/home/user/f.xml");
    check("data/ok/legacy/cache.xml", "data/ok/legacy/cache.xml");

    if (failures == 0) std::cout << "toLocalPath : tous les cas passent\n";
    return failures == 0 ? 0 : 1;
}
