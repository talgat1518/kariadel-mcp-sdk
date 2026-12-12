#include "kariadel/demo.hpp"
namespace kariadel {
Server demo_server(){
    Server server("KariAdel Native MCP","0.5.0-alpha");
    server.add_tool("ping","Check this native MCP prototype. No PC access.",obj({{"type","object"},{"properties",obj()},{"additionalProperties",false}}),[](const Json& a){
        if(!a.as_object().empty())return text_result("No arguments expected",true);
        auto result=text_result("KariAdel Native MCP is running");
        result.as_object()["structuredContent"]=obj({{"ok",true},{"implementation","C++20"},{"version","0.5.0-alpha"}});
        return result;
    });
    server.add_tool("echo","Return a supplied text string without side effects.",obj({{"type","object"},{"properties",obj({{"text",obj({{"type","string"},{"maxLength",4096}})}})},{"required",arr({"text"})},{"additionalProperties",false}}),[](const Json& a){
        auto t=a.find("text");
        if(!t||!t->string()||a.as_object().size()!=1||t->str().size()>4096)return text_result("Expected one text string, at most 4096 UTF-8 bytes",true);
        return text_result(t->str());
    });
    server.add_resource("kariadel://about","About KariAdel","Static SDK information","KariAdel Native MCP SDK - experimental C++20 implementation.");
    server.add_prompt("greeting","Generate a harmless greeting",arr({obj({{"name","name"},{"required",true}})}),[](const Json& a){
        return obj({{"messages",arr({obj({{"role","user"},{"content",obj({{"type","text"},{"text","Hello, "+a.text("name")}})}})})}});
    });
    return server;
}
}
