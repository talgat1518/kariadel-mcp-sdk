#pragma once
#include "kariadel/mcp.hpp"
#include <iosfwd>
namespace kariadel {
// Blocking owner-thread transport with a separate completion writer.
// Explicitly cooperative handlers may run in parallel. EOF requests stop and joins.
// Caller owns streams and server; neither may be used elsewhere while serving.
int serve_stdio(Server& server,std::istream& input,std::ostream& output,
                std::size_t workers=2,std::size_t capacity=16);
}
