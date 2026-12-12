#include "kariadel/mcp.hpp"
#include <iostream>
#include <stdexcept>
using namespace kariadel;
int main(){
    Server s("SDK consumer","1.0");
    s.add_tool("hello","Say hello",obj({{"type","object"}}),[](const Json&){return text_result("Hello from a separately linked SDK consumer");});
    auto q=s.dispatch(R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"consumer","version":"1"}}})");
    if(!q||!parse(*q).find("result"))return 1;
    if(s.dispatch(R"({"jsonrpc":"2.0","method":"notifications/initialized"})"))return 2;
    q=s.dispatch(R"({"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"hello","arguments":{}}})");
    if(!q||q->find("Hello from a separately linked SDK consumer")==std::string::npos)return 3;
    try{s.add_tool("hello","duplicate",obj({{"type","object"}}),[](const Json&){return obj();});return 4;}catch(const std::logic_error&){}
    std::cout<<"SDK static link and custom tool registration passed\n";
}
