#include "kariadel/client.hpp"
#include <climits>
namespace kariadel {
Client::Client(Transport transport,std::string name,std::string version):transport_(std::move(transport)),info_(obj({{"name",std::move(name)},{"version",std::move(version)}})){
    if(!transport_||info_.text("name").empty()||info_.text("version").empty())throw std::invalid_argument("invalid client");
}
Json Client::send(std::string method,Json params,bool modern){
    if(!params.object()||params.find("_meta")||method.empty()||sequence_==INT_MAX)throw std::invalid_argument("invalid request");
    if(modern)params.as_object()["_meta"]=obj({{"io.modelcontextprotocol/protocolVersion","2026-07-28"},{"io.modelcontextprotocol/clientCapabilities",obj()},{"io.modelcontextprotocol/clientInfo",info_}});
    auto id=++sequence_;
    auto raw=transport_(dump(obj({{"jsonrpc","2.0"},{"id",id},{"method",method},{"params",std::move(params)}})));
    if(!raw)throw std::runtime_error("missing response");
    auto reply=parse(*raw);auto rid=reply.find("id");
    if(!reply.object()||reply.text("jsonrpc")!="2.0"||!rid||!rid->number()||std::get<Number>(rid->v).lexeme!=std::to_string(id))throw std::runtime_error("response ID mismatch");
    auto value=reply.find("result");auto error=reply.find("error");
    if(bool(value)==bool(error))throw std::runtime_error("invalid response");
    if(error){auto code=error->find("code");if(!error->object()||!code||!code->number()||error->text("message").empty())throw std::runtime_error("invalid RPC error");throw RpcError(*error);}
    if(!value->object())throw std::runtime_error("invalid result");
    if(modern&&value->text("resultType")!="complete")throw std::runtime_error("unsupported result type");
    return *value;
}
void Client::connect(Mode mode){
    if(attempted_)throw std::logic_error("client transport already used for initialization");
    attempted_=true;mode_=mode;
    if(mode==Mode::Modern){
        auto reply=send("server/discover",obj(),true);
        auto versions=reply.find("supportedVersions");
        if(!versions||!std::holds_alternative<Json::Array>(versions->v))throw std::runtime_error("missing supported versions");
        bool found=false;for(const auto& v:std::get<Json::Array>(versions->v))if(v.string()&&v.str()=="2026-07-28")found=true;
        if(!found)throw std::runtime_error("modern protocol unsupported");
        negotiated_="2026-07-28";
    }else{
        auto reply=send("initialize",obj({{"protocolVersion","2025-11-25"},{"capabilities",obj()},{"clientInfo",info_}}),false);
        negotiated_=reply.text("protocolVersion");
        if(negotiated_!="2025-11-25"&&negotiated_!="2025-06-18"&&negotiated_!="2025-03-26"&&negotiated_!="2024-11-05")throw std::runtime_error("unsupported negotiated version");
        if(transport_(R"({"jsonrpc":"2.0","method":"notifications/initialized"})"))throw std::runtime_error("unexpected notification response");
    }
    connected_=true;
}
Json Client::request(std::string method,Json params){
    if(!connected_)throw std::logic_error("connect first");
    return send(std::move(method),std::move(params),mode_==Mode::Modern);
}
Json Client::list_tools(std::optional<std::string> cursor){return request("tools/list",cursor?obj({{"cursor",*cursor}}):obj());}
Json Client::call_tool(std::string name,Json args){return request("tools/call",obj({{"name",std::move(name)},{"arguments",std::move(args)}}));}
Json Client::list_resources(std::optional<std::string> cursor){return request("resources/list",cursor?obj({{"cursor",*cursor}}):obj());}
Json Client::read_resource(std::string uri){return request("resources/read",obj({{"uri",std::move(uri)}}));}
Json Client::list_prompts(std::optional<std::string> cursor){return request("prompts/list",cursor?obj({{"cursor",*cursor}}):obj());}
Json Client::get_prompt(std::string name,Json args){return request("prompts/get",obj({{"name",std::move(name)},{"arguments",std::move(args)}}));}
}
