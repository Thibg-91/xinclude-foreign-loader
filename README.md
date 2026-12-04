# xinclude-foreign-loader

POC C++17 / libxml2 : un document **validé par XSD** inclut, via `xi:include`,
des fichiers XML d'un **autre formalisme**, non validés par XSD et chargés par
un **loader dédié** qui travaille directement sur un `xmlNodePtr`.

## Le problème

- Le format principal est validé par un XSD et utilise `xi:include`.
- Certains fichiers inclus suivent un format « legacy » : pas de namespace,
  pas de XSD, leur propre loader.
- Ces fichiers legacy peuvent eux-mêmes inclure d'autres fichiers legacy.
- Le contenu legacy doit rester **dans l'arbre principal** (le loader reçoit un nœud).
- On veut garder la syntaxe standard `xi:include`.

## Stratégie retenue

```
main.xml ──parse──▶ xmlDoc
                      │ 1. xmlXIncludeProcessFlags   (tout est fusionné, imbriqués compris)
                      │ 2. fixIncludeProvenance      (xml:base exact partout, voir piège n°3)
                      │ 3. xmlSchemaValidateDoc      (points d'extension en processContents="skip")
                      │ 4. lecture du format principal
                      ▼ 5. dispatch : chaque racine SANS namespace → loadLegacyPlugin(xmlNodePtr)
```

Le XSD déclare explicitement où le contenu étranger peut arriver :

```xml
<xs:element name="plugins">
  <xs:complexType><xs:sequence>
    <xs:any namespace="##local" processContents="skip" minOccurs="0" maxOccurs="unbounded"/>
  </xs:sequence></xs:complexType>
</xs:element>
```

Le loader legacy fait sa propre validation (attributs obligatoires, éléments
inconnus…) et rapporte ses erreurs avec le **vrai fichier et la vraie ligne**.

## Les pièges mis en lumière

| # | Piège | Ce que fait le POC | Test |
|---|-------|--------------------|------|
| 1 | En XSD 1.0, `##other` **exclut** les éléments sans namespace : le contenu legacy est rejeté. | `##local` (ou le namespace exact du format étranger). | `pitfall_other` |
| 2 | Après XInclude, `err->file` des erreurs XSD désigne le document **principal**, alors que `err->line` est la ligne du fichier **inclus**. | Le handler structuré utilise `err->node` + `xmlNodeGetBase()`. | `xsd_error` |
| 3 | libxml2 **ne pose pas `xml:base`** quand le chemin relatif ne contient pas de `/` (fichier inclus depuis le même dossier). Sans correction, on attribue le nœud au fichier parent. Les marqueurs des includes imbriqués perdent en plus leur attribut `href` lors de la copie. | `src/provenance.cpp` s'appuie sur les marqueurs `XML_XINCLUDE_START/END` (présents à tous les niveaux, dans l'ordre du document) et pose un `xml:base` exact. | `ok`, `legacy_error`, `pitfall_no_markers` |
| 4 | Les marqueurs `XML_XINCLUDE_START/END` restent dans l'arbre comme nœuds frères. | Les parcours les ignorent explicitement ; ils sont **gardés** (pas de `XML_PARSE_NOXINCNODE`) car la passe n°3 en a besoin. | — |
| 5 | Les fragments du format principal inclus reçoivent `xml:base` : le XSD doit l'autoriser. | `xs:anyAttribute namespace="http://www.w3.org/XML/1998/namespace"` sur `service`. | `ok` |
| 6 | Les chemins relatifs écrits dans un fichier inclus doivent être résolus par rapport à **ce** fichier. | `xmlBuildURI(href, xmlNodeGetBase(node))`. | `ok` (`resource`) |
| 7 | `xmlGetLineNo` plafonne à 65535 sans option. | `XML_PARSE_BIG_LINES`, passé aussi à XInclude. | — |
| 8 | La signature du callback structuré change en libxml2 2.12 (`const xmlError*`). | Alias `XmlErrorArg` selon `LIBXML_VERSION`. | — |

Le piège n°3 est vérifié dans le code source de libxml2 (`xinclude.c`, commentaire
*"If the URI doesn't contain a slash, it's not relative"*) et reproduit sur
2.9.14 et 2.14.6.

## Arborescence

```
schemas/config.xsd               XSD du format principal (point d'extension en ##local)
schemas/config_pitfall_other.xsd même XSD avec ##other (piège n°1)
src/config_loader.*              pipeline complet + dispatch
src/legacy_loader.*              loader du format étranger (prend un xmlNodePtr)
src/provenance.*                 correction de xml:base (piège n°3)
src/diagnostics.*                handler structuré libxml2, localisation corrigée
src/location.*                   xmlNodeGetBase / xmlGetLineNo / xmlBuildURI
data/ok/                         cas nominal (includes imbriqués, même dossier, sous-dossiers)
data/legacy-error/               erreur dans un fichier legacy inclus au 2e niveau
data/xsd-error/                  erreur XSD dans un fragment inclus
tests/run_case.cmake             vérifie code de retour + sortie
```

## Build

Linux :

```sh
sudo apt install libxml2-dev cmake g++
cmake -S . -B build && cmake --build build
cd build && ctest --output-on-failure
```

Windows / MSVC avec Conan 2 (adapter la version de libxml2 à ce que propose ton remote) :

```sh
conan install . --output-folder=build --build=missing -s build_type=Release
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=build/conan_toolchain.cmake
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Exécution

```sh
./build/xidemo --schema schemas/config.xsd data/ok/main.xml
./build/xidemo --schema schemas/config.xsd --dump data/ok/main.xml        # arbre après XInclude
./build/xidemo --schema schemas/config.xsd --no-xinclude-nodes data/legacy-error/main.xml
```

Sortie du cas nominal :

```
Config 'demo' chargée (4 xi:include résolus au 1er niveau, 8 marqueurs XINCLUDE_START/END ignorés)
  provenance : 2 xml:base ajoutés par la passe de correction
  services (format principal, validé XSD) :
    - api:8080   @ data/ok/main.xml:8
    - db:5432   @ data/ok/fragments/service-db.xml:2
    - cache:6379   @ data/ok/service-cache.xml:3
  plugins (format legacy, loader dédié) :
    - plugin 'cache'   @ data/ok/legacy/cache.xml:3
        param ttl = 60   @ data/ok/legacy/cache.xml:4
        param log-level = info   @ data/ok/legacy/common/defaults.xml:4
        param max-entries = 10000   @ data/ok/legacy/cache-tuning.xml:4
        ...
```

Sans la passe de provenance (`--no-xinclude-nodes`), `cache:6379` serait
attribué à `main.xml:3` et `max-entries` à `cache.xml:4`.

## Limites connues

- Un `xi:fallback` activé est attribué au fichier qui le contient ; les
  `xi:include` situés à l'intérieur d'un `xi:fallback` ne sont pas suivis par
  la passe de provenance.
- La passe relit chaque fichier inclus une fois (sans XInclude) pour lister ses
  `xi:include` ; un cache évite les relectures.
- Si le XSD principal n'a pas de `targetNamespace`, `##local` ne permet plus de
  distinguer les deux formats : il faut alors donner un namespace au format
  étranger, ou déclarer sa racine dans le XSD avec un contenu libre
  (`xs:any` et `xs:anyAttribute` en `skip`, `mixed="true"`) et la détecter par son nom.
