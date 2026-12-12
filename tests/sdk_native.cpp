#include "kariadel/client.hpp"
#include "kariadel/schema.hpp"
#include <iostream>
#include <stdexcept>
#include <type_traits>
using namespace kariadel;
void require(bool v){if(!v)throw std::runtime_error("test assertion failed");}
int main(){
    auto schema=parse(R"({"type":"object","properties":{"items":{"type":"array","items":{"type":"string","minLength":1,"maxLength":2},"maxItems":2}},"required":["items"],"additionalProperties":false})");
    check_input_schema(schema);
    require(matches_input_schema(schema,parse(R"({"items":["🌍","ab"]})")));
    for(const auto* bad:{R"({})",R"({"items":[1]})",R"({"items":["abc"]})",R"({"items":["a","b","c"]})",R"({"items":[],"extra":true})",R"({"items":[""]})"})require(!matches_input_schema(schema,parse(bad)));
    for(const auto* bad:{R"({"type":"object","$ref":"other"})",R"({"type":"object","required":["missing"]})",R"({"type":"object","properties":{"x":{"type":"string","minLength":3,"maxLength":1}}})"}){
        bool rejected=false;try{check_input_schema(parse(bad));}catch(const std::invalid_argument&){rejected=true;}require(rejected);
    }
    for(const auto* bad:{R"({"type":"object","required":true})",R"({"type":"object","additionalProperties":"no"})",R"({"type":"object","properties":{"x":{"type":"array","items":true}}})"}){
        require(!matches_input_schema(parse(bad),obj({{"x",arr()}})));
    }
    for(auto mode:{Client::Mode::Legacy,Client::Mode::Modern}){
        Server server("Exception fixture","1");
        server.add_tool("throws","Synthetic nonstandard exception",obj({{"type","object"}}),[](const Json&)->Json{throw 1;});
        server.add_prompt("throws","Synthetic nonstandard exception",arr(),[](const Json&)->Json{throw 1;});
        Client client([&](std::string_view frame){return server.dispatch(frame);});client.connect(mode);
        require(std::get<bool>(client.call_tool("throws").find("isError")->v));
        bool rejected=false;try{client.get_prompt("throws");}catch(const RpcError&){rejected=true;}require(rejected&&client.connected());
    }
    for(auto mode:{Client::Mode::Legacy,Client::Mode::Modern}){
        Server server("SDK test","1");
        int calls=0;
        server.add_tool("validate","Validation test",schema,[&](const Json&){++calls;return text_result("ok");});
        server.add_resource("kariadel://test","Static","Demo","test");
        server.add_prompt("hello","Test",arr({obj({{"name","name"},{"required",true}})}),[](const Json& a){
            return obj({{"messages",arr({obj({{"role","user"},{"content",obj({{"type","text"},{"text",a.text("name")}})}})})}});
        });
        Client client([&](std::string_view frame){return server.dispatch(frame);});
        client.connect(mode);
        require(std::get<Json::Array>(client.list_tools().find("tools")->v).size()==1);
        require(!std::get<bool>(client.call_tool("validate",parse(R"({"items":["ok"]})")).find("isError")->v));
        require(std::get<bool>(client.call_tool("validate",parse(R"({"items":[1]})")).find("isError")->v));
        require(calls==1);
        require(client.list_resources().find("resources")!=nullptr);
        require(client.read_resource("kariadel://test").find("contents")!=nullptr);
        require(client.list_prompts().find("prompts")!=nullptr);
        require(client.get_prompt("hello",obj({{"name","hi"}})).find("messages")!=nullptr);
        bool rejected=false;try{client.get_prompt("hello");}catch(const RpcError&){rejected=true;}require(rejected);
        rejected=false;try{client.read_resource("file:///not-a-resource");}catch(const RpcError&){rejected=true;}require(rejected);
    }
    for(auto mode:{Client::Mode::Legacy,Client::Mode::Modern}){
        Server server("Content fixtures","1");
        server.add_binary_resource("test://bytes","Bytes","Literal binary",std::string("\0\xff\x01",3));
        auto schema=obj({{"type","object"}});
        int fixture_index=0;
        for(const auto* value:{R"({"content":[{"type":"text"}]})",R"({"content":[{"type":"image","mimeType":"image/png","data":"A==="}]})",R"({"content":[{"type":"audio","mimeType":"audio/wav","data":"AB=="}]})",R"({"content":[{"type":"resource","resource":{"uri":"test://x","text":"x","blob":"eA=="}}]})",R"({"content":[],"structuredContent":false})"}){
            auto name="invalid"+std::to_string(fixture_index++);
            server.add_tool(name,"Invalid fixture",schema,[value](const Json&){return parse(value);});
        }
        server.add_tool("valid","Valid fixture",schema,[](const Json&){return parse(R"({"content":[{"type":"image","mimeType":"image/png","data":"AA=="}]})");});
        server.add_prompt("invalid_prompt","Invalid",arr(),[](const Json&){return parse(R"({"messages":[{"role":"system","content":{"type":"text","text":"fixture"}}]})");});
        Client client([&](std::string_view frame){return server.dispatch(frame);});client.connect(mode);
        auto result=client.read_resource("test://bytes");
        const auto& content=std::get<Json::Array>(result.find("contents")->v).at(0);
        require(content.text("blob")=="AP8B"&&!content.find("text"));
        auto tools=client.list_tools();
        for(const auto& tool:std::get<Json::Array>(tools.find("tools")->v)){
            auto name=tool.text("name");auto response=client.call_tool(name);
            if(name=="valid")require(response.find("content")!=nullptr&&!response.find("isError"));
            else require(std::get<bool>(response.find("isError")->v));
        }
        bool rejected=false;try{client.get_prompt("invalid_prompt");}catch(const RpcError&){rejected=true;}require(rejected);
    }
    // Check pagination against a catalog larger than two pages.
    for(auto mode:{Client::Mode::Legacy,Client::Mode::Modern}){
        Server server("Pagination","1");
        for(int i=0;i<70;++i){
            auto n=std::to_string(100+i);
            server.add_tool("tool"+n,"Demo",obj({{"type","object"}}),[](const Json&){return text_result("ok");});
            server.add_resource("kariadel://"+n,n,"Demo","static");
            server.add_prompt("prompt"+n,"Demo",arr(),[](const Json&){return obj({{"messages",arr()}});});
        }
        Client client([&](std::string_view frame){return server.dispatch(frame);});client.connect(mode);
        for(auto method:{"tools/list","resources/list","prompts/list"}){
            auto field=std::string(method).substr(0,std::string(method).find('/'));
            auto result=client.request(method);size_t total=0,pages=0;std::string cursor;
            for(;;){
                total+=std::get<Json::Array>(result.find(field)->v).size();++pages;
                cursor=result.text("nextCursor");if(cursor.empty())break;
                require(pages<4);result=client.request(method,obj({{"cursor",cursor}}));
            }
            require(total==70&&pages==3);
        }
        auto first=client.list_tools();auto cursor=first.text("nextCursor");
        require(std::get<Json::Array>(client.list_tools(cursor).find("tools")->v).size()==32);
        for(auto invalid:{"tools/list:70:0","tools/list:70:999","resources/list:70:32","tools/list:71:32"}){
            bool rejected=false;try{client.list_tools(invalid);}catch(const RpcError&){rejected=true;}require(rejected);
        }
    }
    for(auto text:{std::string(5*1024*1024,'a'),std::string(800000,'\0')}){
        bool rejected=false;try{dump(Json(text));}catch(const std::runtime_error&){rejected=true;}require(rejected);
    }
    {
        Server server("Limits","1");
        bool rejected=false;
        try{server.add_tool("huge",std::string(17000,'x'),obj({{"type","object"}}),[](const Json&){return text_result("ok");});}
        catch(const std::invalid_argument&){rejected=true;}
        require(rejected);
        server.add_tool("malformed","Malformed tool handler",obj({{"type","object"}}),[](const Json&){return obj();});
        server.add_tool("large","Oversized result",obj({{"type","object"}}),[](const Json&){return text_result(std::string(1100000,'x'));});
        Client client([&](std::string_view frame){return server.dispatch(frame);});
        client.connect(Client::Mode::Modern);
        require(std::get<bool>(client.call_tool("malformed").find("isError")->v));
        rejected=false;try{client.call_tool("large");}catch(const RpcError&){rejected=true;}require(rejected);
        require(client.request("ping").object());
        rejected=false;try{server.add_resource("kariadel://late","Late","Late","data");}catch(const std::logic_error&){rejected=true;}require(rejected);
    }
    for(size_t n:{size_t(1000),size_t(100000),size_t(1048574)}){
        Json value(std::string(n,'a'));auto encoded=dump(value);
        require(parse(encoded).str()==value.str());
    }
    static_assert(!std::is_copy_constructible_v<Client>);
    static_assert(!std::is_move_constructible_v<Client>);
    {
        Json::Array nodes(99999,Json(nullptr));
        require(std::get<Json::Array>(parse(dump(Json(nodes))).v).size()==99999);
        nodes.emplace_back(nullptr);
        bool rejected=false;try{dump(Json(nodes));}catch(const std::runtime_error&){rejected=true;}require(rejected);
    }
    for(auto mode:{Client::Mode::Legacy,Client::Mode::Modern}){
        Server server("Peer","1");
        int calls=0;
        server.add_tool("sample","Fixture",obj({{"type","object"}}),[](const Json&){return text_result("ok");});
        Client client([&](std::string_view frame)->std::optional<std::string>{
            ++calls;return server.dispatch(frame);
        });
        client.connect(mode);
        require(client.connected()&&client.server_info().text("name")=="Peer");
        require(client.server_capabilities().find("tools")!=nullptr);
        auto before=calls;
        bool rejected=false;try{client.request("ping",obj({{"bad",std::string(1100000,'x')}}));}catch(const std::runtime_error&){rejected=true;}
        require(rejected&&client.connected()&&calls==before);
        rejected=false;try{client.call_tool("unknown");}catch(const RpcError&){rejected=true;}
        require(rejected&&client.connected());
        require(client.request("ping").object());
    }
    for(const auto* bad: {
        R"({"jsonrpc":"2.0","id":2,"result":{"tools":{}}})",
        R"({"jsonrpc":"2.0","id":2,"result":{"tools":[],"nextCursor":false}})",
        R"({"jsonrpc":"2.0","id":2,"error":{"code":1.5,"message":"bad"}})",
        R"({"jsonrpc":"2.0","id":999,"result":{"tools":[]}})",
        R"({"jsonrpc":"2.0","id":2,"result":{},"error":{"code":-1,"message":"bad"}})",
        "{"
    }){
        Server server("Peer","1");
        int sent=0;
        Client client([&](std::string_view frame)->std::optional<std::string>{
            ++sent;if(sent<=2)return server.dispatch(frame);return std::string(bad);
        });
        client.connect(Client::Mode::Legacy);
        bool rejected=false;try{client.list_tools();}catch(const std::runtime_error&){rejected=true;}
        require(rejected&&!client.connected()&&client.protocol_version().empty());
        auto before=sent;
        rejected=false;try{client.request("ping");}catch(const std::logic_error&){rejected=true;}
        require(rejected&&sent==before);
        rejected=false;try{client.connect(Client::Mode::Legacy);}catch(const std::logic_error&){rejected=true;}
        require(rejected&&sent==before);
    }
    {
        Client invalid_handshake([](std::string_view)->std::optional<std::string>{
            return R"({"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2025-11-25","capabilities":{}}})";
        });
        bool rejected=false;try{invalid_handshake.connect(Client::Mode::Legacy);}catch(const std::runtime_error&){rejected=true;}
        require(rejected&&!invalid_handshake.connected());
    }
    {
        Server server("Peer","1");
        Client* self=nullptr;
        int calls=0;
        Client client([&](std::string_view frame)->std::optional<std::string>{
            if(++calls==3){
                bool rejected=false;try{self->request("ping");}catch(const std::logic_error&){rejected=true;}
                require(rejected);
            }
            return server.dispatch(frame);
        });
        self=&client;client.connect(Client::Mode::Legacy);
        require(client.request("ping").object()&&calls==3&&client.connected());
    }
    Client invalid([](std::string_view)->std::optional<std::string>{return R"({"jsonrpc":"2.0","id":999,"result":{}})";});
    bool rejected=false;try{invalid.connect(Client::Mode::Legacy);}catch(const std::runtime_error&){rejected=true;}require(rejected);
    std::cout<<"C++ SDK client, schema gate and registration passed in both protocol eras\n";
}
