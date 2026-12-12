#pragma once
#include "kariadel/json.hpp"
namespace kariadel {
// Deliberately restricted JSON Schema subset, not a general validator.
// Reject unsupported keywords at tool registration rather than ignore them.
void check_input_schema(const Json& schema);
// Invalid or unsupported input schemas fail closed (false).
bool matches_input_schema(const Json& schema,const Json& instance);
}
