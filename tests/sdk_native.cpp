#include "kariadel/client.hpp"
#include "kariadel/schema.hpp"
#include <iostream>
#include <stdexcept>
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
    Client invalid([](std::string_view)->std::optional<std::string>{return R"({"jsonrpc":"2.0","id":999,"result":{}})";});
    bool rejected=false;try{invalid.connect(Client::Mode::Legacy);}catch(const std::runtime_error&){rejected=true;}require(rejected);
    std::cout<<"C++ SDK client, schema gate and registration passed in both protocol eras\n";
}
