// The struct schema catalogs, compiled in from src/roon/intern/data/*.json (generated source,
// see EmbedFiles.cmake): the Qt port loaded the same files as Qt resources.
#pragma once

#include <string_view>

namespace loom::intern2::schemadata {

std::string_view structSchemas();        // struct-schemas.json
std::string_view structSchemasExtra();   // struct-schemas-extra.json

} // namespace loom::intern2::schemadata
