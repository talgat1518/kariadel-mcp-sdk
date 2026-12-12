#include "kariadel/client.hpp"
#include <iostream>
#include <stdexcept>
using namespace kariadel;

int main(){
    Server server("Hello MCP","1.0");
    server.add_tool("hello","Return a greeting",
        obj({{"type","object"},{"properties",obj({{"name",obj({{"type","string"},{"minLength",1},{"maxLength",80}})}})},
             {"required",arr({"name"})},{"additionalProperties",false}}),
        [](const Json& args){return text_result("Hello, "+args.text("name")+"!");});
    Client client([&](std::string_view frame){return server.dispatch(frame);});
    client.connect(Client::Mode::Legacy);
    const auto result=client.call_tool("hello",obj({{"name","SDK developer"}}));
    const auto& content=std::get<Json::Array>(result.find("content")->v);
    auto greeting=content.at(0).text("text");
    if(greeting!="Hello, SDK developer!")return 1;
    std::cout<<greeting<<'\n';
}
