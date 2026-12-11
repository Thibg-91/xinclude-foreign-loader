# xinclude-foreign-loader

POC C++17 / libxml2 : un document **validé par XSD** inclut, via `xi:include`,
des fichiers XML d'un **autre formalisme**, non validés par XSD et chargés par
un **loader dédié** qui travaille directement sur un `xmlNodePtr`.

Le dépôt propose **trois variantes** :

| | Variante A : `--mode merge` | Variante B : `--mode resolve` | 🆕 Variante C : `--mode ref` |
|---|---|---|---|
| Syntaxe côté format principal | `xi:include` | `xi:include` (+ 🆕 marqueur `load:format` optionnel) | élément dédié `<legacy-ref href="…"/>` |
| Ordre | XInclude de libxml2, **puis** validation de l'arbre fusionné | Validation **avec** les `xi:include`, **puis** résolution par un résolveur maison | XInclude (format principal seul), validation, **puis** chargement des références |
| Le XSD voit | le contenu inclus (zones étrangères en `skip`) | l'**élément** `xi:include`, jamais le contenu étranger | l'élément `<legacy-ref>`, **typé** (`href` obligatoire) |
| Schéma | `schemas/config.xsd` | `schemas/config_unresolved.xsd` | 🆕 `schemas/config_ref.xsd` |
| Choix du loader | racine sans namespace | 🆕 marqueur sur le `xi:include`, sinon **parent** (`<plugins>`) | le nom de l'élément |
| Contenu legacy dans l'arbre principal | oui | oui | **non** : document séparé |

---

## 🆕 Nouveautés de la v3

### Variante C : élément de référence dédié (`--mode ref`)

Le format principal ne fait pas de `xi:include` vers le format legacy : il
déclare une **référence typée**, validée par le XSD comme le reste.

```xml
<plugins>
  <legacy-ref href="../ok/legacy/cache.xml"/>
</plugins>
```

```xml
<!-- schemas/config_ref.xsd -->
<xs:element name="legacy-ref" minOccurs="0" maxOccurs="unbounded">
  <xs:complexType>
    <xs:attribute name="href" type="xs:anyURI" use="required"/>
  </xs:complexType>
</xs:element>
```

Côté code (`loadLegacyRefs` dans `src/config_loader.cpp`, `loadLegacyFile`
dans `src/legacy_loader.cpp`) :

```cpp
const std::string path = toLocalPath(resolveHref(refNode, href));  // relatif au fichier du <legacy-ref>
DocPtr doc(xmlReadFile(path.c_str(), nullptr, opts));               // document SÉPARÉ
xmlXIncludeProcessFlags(doc.get(), opts);                            // includes imbriqués du format legacy
fixIncludeProvenance(doc.get(), opts);
loadLegacyPlugin(xmlDocGetRootElement(doc.get()), diag);             // = loadFromNode de la classe mère
```

- **Avantages** : rien de magique ; le XSD vérifie la référence (test
  `ref_no_href`) ; aucun conflit entre XSD et XInclude ; la localisation des
  erreurs est juste sans effort, puisque chaque fichier legacy est son propre
  document (`doc->URL`).
- **Limites** : le contenu legacy **n'est pas** dans l'arbre principal ; on
  quitte la syntaxe standard `xi:include` ; le `xmlDoc` est libéré après
  chargement. Si ton loader garde des `xmlNodePtr`, il faut garder le
  `xmlDoc` vivant, par exemple dans un `std::vector<DocPtr>` membre.
- Les fragments du **format principal** passent toujours par un `xi:include`
  classique, résolu par libxml2 : les deux mécanismes cohabitent.

### Variante B : routage par marqueur `load:format`

Le routage par parent (`<plugins>`) oblige à placer le contenu legacy à un
endroit fixe. Le marqueur rend le choix **explicite sur l'include lui-même** :

```xml
<config xmlns="urn:demo:config"
        xmlns:xi="http://www.w3.org/2001/XInclude"
        xmlns:load="urn:demo:loader">
  ...
  <extensions>
    <xi:include load:format="legacy" href="../ok/legacy/metrics.xml"/>
  </extensions>
</config>
```

Ordre des règles (`routeOf` dans `src/resolver.cpp`) :

1. `load:format="legacy"` → loader étranger ; `load:format="dataset"` →
   loader de datasets ; autre valeur → erreur localisée sur le `xi:include`.
2. Sans marqueur : parent `<plugins>` → loader étranger, sinon dataset
   (comportement de la v2, inchangé).

La spec XInclude autorise les attributs d'un **autre namespace** sur
`xi:include` et demande de les ignorer : le document reste un XInclude
valide pour libxml2 et pour tout autre outil.

Le XSD ne voit pas le marqueur (`processContents="skip"`). Un oubli de
marqueur hors de `<plugins>` est donc détecté **plus tard**, quand le loader
de datasets valide le fichier legacy (test `resolve_marker_missing`) :

```
erreur [xsd] data/ok/legacy/metrics.xml:2: Element 'legacy-plugin': No matching global declaration available for the validation root.
```

### Correspondance avec une hiérarchie classe mère / classe fille

Le POC utilise des fonctions libres, mais elles se transposent directement
à un loader legacy (classe mère) dont hérite le loader du format principal :

```cpp
class LegacyLoader {                       // classe mère : format X
public:
    bool loadFile(const std::string& path); // historique = loadLegacyFile (variante C)
protected:
    bool loadFromNode(xmlNodePtr root);     // = loadLegacyPlugin (variantes A, B, C)
};

class ConfigLoader : public LegacyLoader {  // classe fille : format Y (XSD)
    // A/B : pour chaque racine legacy trouvée dans l'arbre -> loadFromNode(node)
    // C   : pour chaque <legacy-ref>                       -> loadFile(path)
};
```

La seule évolution nécessaire dans la classe mère est d'exposer
`loadFromNode` (variantes A et B). La variante C peut se contenter du
point d'entrée par fichier existant.

### Nouveaux tests (7, soit 18 au total)

| Test | Vérifie |
|---|---|
| `resolve_marker_ok` | Routage par marqueur (hors `<plugins>`) et par position dans le même document |
| `resolve_marker_missing` | Marqueur oublié → le fichier legacy est validé comme un dataset et rejeté |
| `resolve_marker_invalid` | Valeur de marqueur inconnue → erreur localisée sur le `xi:include` |
| `ref_ok` | Variante C : mêmes plugins et mêmes localisations que A et B |
| `ref_legacy_error` | Erreur dans un fichier inclus par le fichier référencé → `bad-params.xml:8` |
| `ref_missing` | Fichier référencé introuvable → erreur localisée sur le `<legacy-ref>` |
| `ref_no_href` | `<legacy-ref>` sans `href` → refusé par le XSD |

Testés avec libxml2 **2.9.14** et **2.13.4**, ainsi que sous AddressSanitizer
et UBSan.

### Quelle variante choisir ?

- **C** si tu peux changer la syntaxe : c'est la plus simple et la plus robuste,
  et le XSD vérifie la référence.
- **B avec marqueur** si tu tiens à `xi:include` et au contenu dans l'arbre
  principal, avec des includes legacy à plusieurs endroits.
- **B par position** si le contenu legacy n'arrive qu'à un endroit connu.
- **A** si tu veux laisser libxml2 tout fusionner et valider l'arbre final.

---

## Nouveautés de la v2 : variante B (validation puis résolution)

### Pourquoi

La v1 supposait qu'on valide l'arbre **après** XInclude. Dans une architecture
réelle courante, ce n'est pas le cas : le document principal est validé **avec
ses `xi:include` encore présents**, puis le code résout lui-même chaque include
avec un loader de « datasets ».

Appliquer la v1 telle quelle dans ce contexte produit exactement cette erreur
(reproduite par le test `resolve_pitfall_local`) :

```
Element '{http://www.w3.org/2001/XInclude}include': This element is not expected. Expected is ( * ).
```

`( * )` est la façon dont libxml2 affiche `xs:any namespace="##local"`, soit
« n'importe quel élément **sans namespace** ». L'élément `xi:include` a un
namespace : il est donc refusé. Juste après, le loader de datasets tente de
charger le fichier étranger comme un dataset et échoue lui aussi.

### Ce qui change

**1. Le XSD accepte l'élément `xi:include` lui-même** (`schemas/config_unresolved.xsd`) :

```xml
<xs:element name="plugins">
  <xs:complexType><xs:sequence>
    <xs:any namespace="http://www.w3.org/2001/XInclude" processContents="skip"
            minOccurs="0" maxOccurs="unbounded"/>
  </xs:sequence></xs:complexType>
</xs:element>
```

Dans `<services>`, un `xs:choice` accepte `<service>` **ou** un `xi:include`
vers un dataset.

**2. Le résolveur choisit le loader selon le parent du `xi:include`** (`src/resolver.cpp`) :

```cpp
bool isForeignInclude(const xmlNode* inc) {
    const xmlNode* p = inc->parent;
    return p && p->type == XML_ELEMENT_NODE && hasName(p, "plugins") && inNamespace(p, kMainNs);
}
```

- **Parent `<plugins>` → format étranger** : `xmlReadFile`, puis
  `xmlXIncludeProcessFlags` sur ce fichier seul (ses includes imbriqués sont
  dans le même formalisme, sans XSD), correction de provenance, puis greffe dans l'arbre.
- **Sinon → dataset** : `xmlReadFile`, validation XSD **du fichier seul**,
  greffe, puis ajout de ses propres `xi:include` à la file de résolution.

**3. La greffe pose un `xml:base` explicite**, égal au `href`, sur chaque
racine greffée. La provenance est donc exacte même pour un fichier du même
dossier (le piège n°3 ne se pose pas au niveau principal en variante B) :

```cpp
xmlNode* copy = xmlDocCopyNode(xmlDocGetRootElement(sub), inc->doc, 1);
xmlNodeSetBase(copy, BAD_CAST href.c_str());
xmlFreeNode(xmlReplaceNode(inc, copy));
```

**4. Les `xi:include` sont d'abord collectés, puis traités**, avec une file :
on ne modifie jamais l'arbre pendant qu'on le parcourt.

**5. `toLocalPath`** (`src/location.cpp`) convertit l'URI résolu en chemin
ouvrable : retire `file://`, décode les `%XX` et transforme `/L:/dossier/f.xml`
en `L:/dossier/f.xml`. La barre devant la lettre de lecteur apparaît sous
Windows après résolution d'un URI `file:///L:/...`. Test unitaire : `paths_to_local`.

**6. Les erreurs de chargement sont localisées sur le `xi:include` fautif**,
avec un message par loader :

```
erreur [dataset] data/missing/main.xml:7: could not load this dataset <data/missing/fragments/absent.xml> as <...>
erreur [foreign] data/missing/main.xml:10: impossible de charger <data/missing/legacy/absent.xml> as <...>
```

**7. Erreurs XSD dans un dataset** : comme chaque dataset est validé comme un
document à part, `err->file` est déjà correct. La correction via `err->node`
(piège n°2) n'est utile qu'en variante A.

### Fichiers ajoutés ou modifiés en v2

| Fichier | Statut | Rôle |
|---|---|---|
| `schemas/config_unresolved.xsd` | ajouté | XSD de la variante B : accepte l'élément `xi:include` |
| `src/resolver.hpp`, `src/resolver.cpp` | ajouté | Résolveur maison, routage selon le parent, greffe + `xml:base` |
| `src/schema.hpp`, `src/schema.cpp` | ajouté | Validation XSD extraite, partagée par les deux variantes |
| `tests/test_paths.cpp` | ajouté | Test unitaire de `toLocalPath` |
| `data/missing/` | ajouté | Scénario de fichiers introuvables |
| `src/config_loader.*` | ✏️ modifié | `enum class Mode` ; les étapes 4 et 5 sont communes aux deux variantes |
| `src/location.*` | ✏️ modifié | Ajout de `toLocalPath` |
| `src/main.cpp` | ✏️ modifié | Option `--mode merge\|resolve`, affichage par variante |
| `CMakeLists.txt` | ✏️ modifié | Nouvelles sources, 6 tests de plus (11 au total) |

### Nouveaux tests

| Test | Vérifie |
|---|---|
| `resolve_ok` | Mêmes résultats et **mêmes localisations** que la variante A |
| `resolve_legacy_error` | Erreur dans un fichier étranger imbriqué → `bad-params.xml:8` |
| `resolve_xsd_error` | Erreur XSD dans un dataset → bon fichier, sans correction |
| `resolve_missing` | Fichiers introuvables → message localisé sur le `xi:include` |
| `resolve_pitfall_local` | **Le piège** : variante B + schéma `##local` → `Expected is ( * )` |
| `paths_to_local` | Conversion `/L:/...` → `L:/...`, `file://`, `%20` |

### Adapter la variante B à un code existant

1. Dans le XSD, là où un include étranger est permis, accepter l'**élément**
   `xi:include` (même forme que celle déjà utilisée pour les autres includes).
2. Dans le résolveur existant, **avant** l'appel au loader de datasets,
   tester `isForeignInclude(inc)` et brancher sur le chargement étranger.
3. Utiliser la conversion de chemin déjà en place pour les datasets.
4. Si `xmlReadFile` échoue avec le message du loader de datasets, c'est qu'un
   loader global (`xmlSetExternalEntityLoader`) intercepte aussi ce fichier :
   il doit laisser passer les fichiers étrangers.

---

## Le problème (commun aux deux variantes)

- Le format principal est validé par un XSD et utilise `xi:include`.
- Certains fichiers inclus suivent un format « legacy » : pas de namespace,
  pas de XSD, leur propre loader.
- Ces fichiers legacy peuvent eux-mêmes inclure d'autres fichiers legacy.
- Le contenu legacy doit rester **dans l'arbre principal** (le loader reçoit un nœud).
- On veut garder la syntaxe standard `xi:include`.

## Variante A : XInclude puis validation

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

## Variante B : validation puis résolution

```
main.xml ──parse──▶ xmlDoc (avec ses xi:include)
                      │ 1. xmlSchemaValidateDoc      (le XSD accepte l'élément xi:include)
                      │ 2. resolveIncludes           (file de xi:include, routage selon le parent)
                      │      ├─ parent <plugins> → xmlReadFile + XInclude libxml2 + provenance → greffe
                      │      └─ sinon (dataset)  → xmlReadFile + validation XSD seule → greffe → ses xi:include
                      │ 3. lecture du format principal
                      ▼ 4. dispatch : chaque racine SANS namespace → loadLegacyPlugin(xmlNodePtr)
```

Dans les deux variantes, le loader legacy fait sa propre validation (attributs
obligatoires, éléments inconnus…) et rapporte ses erreurs avec le **vrai
fichier et la vraie ligne**.

## Les pièges mis en lumière

| # | Piège | Ce que fait le POC | Test |
|---|-------|--------------------|------|
| 1 | En XSD 1.0, `##other` **exclut** les éléments sans namespace : le contenu legacy est rejeté. | `##local` (ou le namespace exact du format étranger). | `pitfall_other` |
| 2 | Après XInclude, `err->file` des erreurs XSD désigne le document **principal**, alors que `err->line` est la ligne du fichier **inclus**. | Le handler structuré utilise `err->node` + `xmlNodeGetBase()`. | `xsd_error` |
| 3 | libxml2 **ne pose pas `xml:base`** quand le chemin relatif ne contient pas de `/` (fichier inclus depuis le même dossier). Sans correction, on attribue le nœud au fichier parent. Les marqueurs des includes imbriqués perdent en plus leur attribut `href` lors de la copie. | `src/provenance.cpp` s'appuie sur les marqueurs `XML_XINCLUDE_START/END` (présents à tous les niveaux, dans l'ordre du document) et pose un `xml:base` exact. En variante B, la greffe pose elle-même le `xml:base`. | `ok`, `legacy_error`, `pitfall_no_markers` |
| 4 | Les marqueurs `XML_XINCLUDE_START/END` restent dans l'arbre comme nœuds frères. | Les parcours les ignorent explicitement ; ils sont **gardés** (pas de `XML_PARSE_NOXINCNODE`) car la passe n°3 en a besoin. | — |
| 5 | Les fragments du format principal inclus reçoivent `xml:base` : le XSD doit l'autoriser. | `xs:anyAttribute namespace="http://www.w3.org/XML/1998/namespace"` sur `service`. | `ok`, `resolve_ok` |
| 6 | Les chemins relatifs écrits dans un fichier inclus doivent être résolus par rapport à **ce** fichier. | `xmlBuildURI(href, xmlNodeGetBase(node))`. | `ok` (`resource`) |
| 7 | `xmlGetLineNo` plafonne à 65535 sans option. | `XML_PARSE_BIG_LINES`, passé aussi à XInclude. | — |
| 8 | La signature du callback structuré change en libxml2 2.12 (`const xmlError*`). | Alias `XmlErrorArg` selon `LIBXML_VERSION`. | — |
| 9 | **Valider avant de résoudre avec un XSD prévu pour l'arbre fusionné** : `##local` refuse l'élément `xi:include`, avec le message trompeur `Expected is ( * )`. | Variante B : le XSD accepte l'élément `xi:include` (`config_unresolved.xsd`). | `resolve_pitfall_local` |
| 10 | **`##any` « pour faire taire l'erreur »** : un `xi:include` non résolu passe alors la validation sans bruit. | Ne jamais élargir le joker ; vérifier le retour de `xmlXIncludeProcess*` (-1 = échec). | — |
| 11 | Sous Windows, un URI résolu peut prendre la forme `/L:/...`, qu'on ne peut pas ouvrir tel quel. | `toLocalPath`. | `paths_to_local` |

Le piège n°3 est vérifié dans le code source de libxml2 (`xinclude.c`, commentaire
*"If the URI doesn't contain a slash, it's not relative"*) et reproduit sur
2.9.14 et 2.14.6.

## Arborescence

```
schemas/config.xsd               XSD variante A (point d'extension en ##local)
schemas/config_pitfall_other.xsd même XSD avec ##other (piège n°1)
schemas/config_unresolved.xsd    XSD variante B (accepte l'élément xi:include ; <extensions> pour le marqueur)
schemas/config_ref.xsd           🆕 XSD variante C (<legacy-ref href="..."/>)
src/config_loader.*              les trois pipelines + dispatch commun
src/resolver.*                   résolveur maison de la variante B (🆕 routage par marqueur)
src/schema.*                     validation XSD partagée
src/legacy_loader.*              loader du format étranger (xmlNodePtr ; 🆕 point d'entrée par fichier)
src/provenance.*                 correction de xml:base (piège n°3)
src/diagnostics.*                handler structuré libxml2, localisation corrigée
src/location.*                   xmlNodeGetBase / xmlGetLineNo / xmlBuildURI / toLocalPath
data/ok/                         cas nominal (includes imbriqués, même dossier, sous-dossiers)
data/legacy-error/               erreur dans un fichier legacy inclus au 2e niveau
data/xsd-error/                  erreur XSD dans un fragment inclus
data/missing/                    fichiers inclus introuvables
data/marker/                     🆕 variante B : routage par marqueur load:format
data/ref/                        🆕 variante C : références <legacy-ref>
tests/run_case.cmake             vérifie code de retour + sortie
tests/test_paths.cpp             test unitaire de toLocalPath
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
# Variante A
./build/xidemo --schema schemas/config.xsd data/ok/main.xml
./build/xidemo --schema schemas/config.xsd --dump data/ok/main.xml        # arbre après XInclude
./build/xidemo --schema schemas/config.xsd --no-xinclude-nodes data/legacy-error/main.xml

# Variante B
./build/xidemo --mode resolve --schema schemas/config_unresolved.xsd data/ok/main.xml
./build/xidemo --mode resolve --schema schemas/config_unresolved.xsd --dump data/ok/main.xml
./build/xidemo --mode resolve --schema schemas/config.xsd data/ok/main.xml   # reproduit « Expected is ( * ) »
./build/xidemo --mode resolve --schema schemas/config_unresolved.xsd data/marker/main.xml   # 🆕 marqueur

# 🆕 Variante C
./build/xidemo --mode ref --schema schemas/config_ref.xsd data/ref/main.xml
```

Sortie du cas nominal (variante B ; la variante A donne les mêmes services,
plugins et localisations) :

```
[variante B : validation puis résolution] Config 'demo' chargée (2 datasets, 2 fichiers étrangers)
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

En variante A sans la passe de provenance (`--no-xinclude-nodes`), `cache:6379`
serait attribué à `main.xml:3` et `max-entries` à `cache.xml:4`.

## Limites connues

- Un `xi:fallback` activé est attribué au fichier qui le contient ; les
  `xi:include` situés à l'intérieur d'un `xi:fallback` ne sont pas suivis par
  la passe de provenance.
- La passe de provenance relit chaque fichier inclus une fois (sans XInclude)
  pour lister ses `xi:include` ; un cache évite les relectures.
- Le résolveur de la variante B ne gère que les inclusions de fichiers
  entiers (`href`) : pas de `xpointer`, de `parse="text"` ni de `xi:fallback`
  pour les datasets. Il ne détecte pas les inclusions circulaires entre datasets.
- 🆕 Variante C : pas de détection des références circulaires (un fichier
  legacy ne peut pas contenir de `<legacy-ref>`, seulement des `xi:include`
  de son propre format). Le `xmlDoc` de chaque fichier legacy est libéré après
  chargement.
- 🆕 Le marqueur `load:format` n'est pas validé par le XSD (`skip`). Pour le
  faire, il faudrait un petit XSD pour le namespace XInclude, importé par le
  schéma principal, qui déclare `xi:include` avec `href` et
  `xs:anyAttribute namespace="##other"`.
- `toLocalPath` n'a été testé que sous Linux ; la conversion Windows est
  couverte par le test unitaire, pas par une exécution réelle sous Windows.
- Si le XSD principal n'a pas de `targetNamespace`, `##local` ne permet plus de
  distinguer les deux formats : il faut alors donner un namespace au format
  étranger, ou déclarer sa racine dans le XSD avec un contenu libre
  (`xs:any` et `xs:anyAttribute` en `skip`, `mixed="true"`) et la détecter par son nom.
