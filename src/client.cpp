#include "kariadel/client.hpp"
#include <climits>
#include <charconv>
namespace kariadel {
namespace {
bool identity(const Json* j){
    return j&&j->object()&&!j->text("name").empty()&&!j->text("version").empty();
}
bool integer_code(const Json* j){
    if(!j||!j->number())return false;
    auto& s=std::get<Number>(j->v).lexeme;int n=0;
    auto p=std::from_chars(s.data(),s.data()+s.size(),n);
    return p.ec==std::errc{}&&p.ptr==s.data()+s.size();
}
bool array_field(const Json& j,const char* key){
    auto p=j.find(key);return p&&std::holds_alternative<Json::Array>(p->v);
}
struct BusyGuard {
    bool& value;
    explicit BusyGuard(bool& b):value(b){if(value)throw std::logic_error("reentrant client call");value=true;}
    ~BusyGuard(){value=false;}
};
}
void Client::invalidate() noexcept {
    connected_=false;negotiated_.clear();
}
Client::Client(Transport transport,std::string name,std::string version):transport_(std::move(transport)),info_(obj({{"name",std::move(name)},{"version",std::move(version)}})){
    if(!transport_||!identity(&info_)||info_.text("name").size()>256||info_.text("version").size()>128||
       !valid_utf8(info_.text("name"))||!valid_utf8(info_.text("version")))throw std::invalid_argument("invalid client");
}
Json Client::send(std::string method,Json params,bool modern){
    if(!params.object()||params.find("_meta")||method.empty()||sequence_==INT_MAX)throw std::invalid_argument("invalid request");
    if(modern)params.as_object()["_meta"]=obj({{"io.modelcontextprotocol/protocolVersion","2026-07-28"},{"io.modelcontextprotocol/clientCapabilities",obj()},{"io.modelcontextprotocol/clientInfo",info_}});
    auto id=sequence_+1;
    auto frame=dump(obj({{"jsonrpc","2.0"},{"id",id},{"method",method},{"params",std::move(params)}}));
    sequence_=id;
    try {
    auto raw=transport_(frame);
    if(!raw)throw std::runtime_error("missing response");
    auto reply=parse(*raw);auto rid=reply.find("id");
    if(!reply.object()||reply.text("jsonrpc")!="2.0"||!rid||!rid->number()||std::get<Number>(rid->v).lexeme!=std::to_string(id))throw std::runtime_error("response ID mismatch");
    auto value=reply.find("result");auto error=reply.find("error");
    if(bool(value)==bool(error))throw std::runtime_error("invalid response");
    if(error){
        auto message=error->find("message");
        if(!error->object()||!integer_code(error->find("code"))||!message||!message->string())throw std::runtime_error("invalid RPC error");
        throw RpcError(*error);
    }
    if(!value->object())throw std::runtime_error("invalid result");
    if(modern&&value->text("resultType")!="complete")throw std::runtime_error("unsupported result type");
    return *value;
    }catch(const RpcError&){throw;}
    catch(...){invalidate();throw;}
}
void Client::connect(Mode mode){
    if(attempted_)throw std::logic_error("client transport already used for initialization");
    BusyGuard guard(busy_);
    attempted_=true;mode_=mode;
    try{
    if(mode==Mode::Modern){
        auto reply=send("server/discover",obj(),true);
        auto versions=reply.find("supportedVersions");
        if(!versions||!std::holds_alternative<Json::Array>(versions->v))throw std::runtime_error("missing supported versions");
        bool found=false;for(const auto& v:std::get<Json::Array>(versions->v)){
            if(!v.string()||v.str().empty())throw std::runtime_error("invalid supported version");
            if(v.str()=="2026-07-28")found=true;
        }
        auto caps=reply.find("capabilities");if(!caps||!caps->object())throw std::runtime_error("invalid server capabilities");
        server_caps_=*caps;
        auto meta=reply.find("_meta");
        if(meta&&!meta->object())throw std::runtime_error("invalid response metadata");
        auto server=meta?meta->find("io.modelcontextprotocol/serverInfo"):nullptr;
        if(server){if(!identity(server))throw std::runtime_error("invalid server identity");server_info_=*server;}
        if(!found)throw std::runtime_error("modern protocol unsupported");
        negotiated_="2026-07-28";
    }else{
        auto reply=send("initialize",obj({{"protocolVersion","2025-11-25"},{"capabilities",obj()},{"clientInfo",info_}}),false);
        auto caps=reply.find("capabilities");auto server=reply.find("serverInfo");
        if(!caps||!caps->object()||!identity(server))throw std::runtime_error("invalid initialize result");
        server_caps_=*caps;server_info_=*server;
        negotiated_=reply.text("protocolVersion");
        if(negotiated_!="2025-11-25"&&negotiated_!="2025-06-18"&&negotiated_!="2025-03-26"&&negotiated_!="2024-11-05")throw std::runtime_error("unsupported negotiated version");
        if(transport_(R"({"jsonrpc":"2.0","method":"notifications/initialized"})"))throw std::runtime_error("unexpected notification response");
    }
    connected_=true;
    }catch(...){invalidate();throw;}
}
Json Client::request(std::string method,Json params){
    if(!connected_)throw std::logic_error("connect first");
    BusyGuard guard(busy_);
    return send(std::move(method),std::move(params),mode_==Mode::Modern);
}
Json Client::array_result(std::string method,Json params,const char* field){
    auto reply=request(std::move(method),std::move(params));
    if(!array_field(reply,field)){invalidate();throw std::runtime_error("invalid result array");}
    if(auto cursor=reply.find("nextCursor");cursor&&!cursor->string()){
        invalidate();throw std::runtime_error("invalid next cursor");
    }
    return reply;
}
Json Client::list_tools(std::optional<std::string> cursor){return array_result("tools/list",cursor?obj({{"cursor",*cursor}}):obj(),"tools");}
Json Client::call_tool(std::string name,Json args){
    auto result=array_result("tools/call",obj({{"name",std::move(name)},{"arguments",std::move(args)}}),"content");
    if(auto p=result.find("isError");p&&!std::holds_alternative<bool>(p->v)){invalidate();throw std::runtime_error("invalid tool error flag");}
    return result;
}
Json Client::list_resources(std::optional<std::string> cursor){return array_result("resources/list",cursor?obj({{"cursor",*cursor}}):obj(),"resources");}
Json Client::read_resource(std::string uri){return array_result("resources/read",obj({{"uri",std::move(uri)}}),"contents");}
Json Client::list_prompts(std::optional<std::string> cursor){return array_result("prompts/list",cursor?obj({{"cursor",*cursor}}):obj(),"prompts");}
Json Client::get_prompt(std::string name,Json args){return array_result("prompts/get",obj({{"name",std::move(name)},{"arguments",std::move(args)}}),"messages");}
}
