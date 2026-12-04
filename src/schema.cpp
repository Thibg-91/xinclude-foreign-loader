#include "schema.hpp"
#include "xml_raii.hpp"

namespace xfl {

bool validateWithSchema(xmlDoc* doc, const std::string& schemaPath) {
    SchemaParserPtr pctxt(xmlSchemaNewParserCtxt(schemaPath.c_str()));
    if (!pctxt) return false;
    SchemaPtr schema(xmlSchemaParse(pctxt.get()));
    if (!schema) return false;
    SchemaValidPtr vctxt(xmlSchemaNewValidCtxt(schema.get()));
    if (!vctxt) return false;
    return xmlSchemaValidateDoc(vctxt.get(), doc) == 0;
}

} // namespace xfl
