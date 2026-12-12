#include "kariadel/mcp.hpp"
#include "kariadel/schema.hpp"
#include <algorithm>
#include <charconv>
namespace kariadel {
namespace {
constexpr auto modern="2026-07-28";
constexpr auto legacy="2025-11-25";
constexpr auto meta_version="io.modelcontextprotocol/protocolVersion";
constexpr auto meta_caps="io.modelcontextprotocol/clientCapabilities";
constexpr auto meta_server="io.modelcontextprotocol/serverInfo";
Json err(Json id,int code,std::string message,Json data=nullptr){
    auto e=obj({{"code",code},{"message",std::move(message)}});
    if(!std::holds_alternative<std::nullptr_t>(data.v))e.as_object().emplace("data",std::move(data));
    return obj({{"jsonrpc","2.0"},{"id",std::move(id)},{"error",std::move(e)}});
}
bool id_ok(const Json& id){
    if(id.string())return id.str().size()<=1024;
    if(!id.number())return false;
    return std::get<Number>(id.v).lexeme.size()<=32&&std::get<Number>(id.v).lexeme.find_first_of(".eE")==std::string::npos;
}
Json supported(){return arr({modern,legacy,"2025-06-18","2025-03-26","2024-11-05"});}
// Cursors are opaque to callers and bound to the list operation and registry size.
std::optional<Json> page(const Json& params,const std::string& method,const char* field,const Json::Array& entries){
    constexpr size_t page_size=32;
    size_t offset=0;
    const auto prefix=method+":"+std::to_string(entries.size())+":";
    if(auto cursor=params.find("cursor")){
        if(!cursor->string()||!cursor->str().starts_with(prefix))return std::nullopt;
        auto v=std::string_view(cursor->str()).substr(prefix.size());
        auto parsed=std::from_chars(v.data(),v.data()+v.size(),offset);
        if(parsed.ec!=std::errc{}||parsed.ptr!=v.data()+v.size()||offset==0||offset>=entries.size()||offset%page_size!=0)return std::nullopt;
    }
    auto end=std::min(entries.size(),offset+page_size);
    Json::Array chunk(entries.begin()+offset,entries.begin()+end);
    auto result=obj({{field,std::move(chunk)}});
    if(end<entries.size())result.as_object()["nextCursor"]=prefix+std::to_string(end);
    return result;
}
constexpr std::string_view alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::string base64(std::string_view data){
    std::string result;result.reserve((data.size()+2)/3*4);
    for(size_t i=0;i<data.size();i+=3){
        unsigned a=static_cast<unsigned char>(data[i]),b=i+1<data.size()?static_cast<unsigned char>(data[i+1]):0,c=i+2<data.size()?static_cast<unsigned char>(data[i+2]):0;
        result+=alphabet[a>>2];result+=alphabet[((a&3)<<4)|(b>>4)];
        result+=i+1<data.size()?alphabet[((b&15)<<2)|(c>>6)]:'=';
        result+=i+2<data.size()?alphabet[c&63]:'=';
    }
    return result;
}
bool valid_base64(std::string_view data){
    if(data.size()%4!=0)return false;
    if(data.empty())return true;
    size_t padding=data.ends_with("==")?2:data.ends_with("=")?1:0;
    for(size_t i=0;i<data.size()-padding;++i)
        if(alphabet.find(data[i])==std::string_view::npos)return false;
    if(padding){
        auto last=alphabet.find(data[data.size()-padding-1]);
        if(last==std::string_view::npos||last%(padding==2?16:4)!=0)return false;
    }
    return true;
}
bool string_field(const Json& j,const char* key){
    auto v=j.find(key);return v&&v->string();
}
bool resource_content(const Json& value){
    if(!value.object()||value.text("uri").empty())return false;
    if(auto mime=value.find("mimeType");mime&&(!mime->string()||mime->str().empty()))return false;
    auto text=value.find("text"),blob=value.find("blob");
    return bool(text)!=bool(blob)&&((text&&text->string())||(blob&&blob->string()&&valid_base64(blob->str())));
}
bool content_block(const Json& value,bool prompt){
    if(!value.object())return false;
    auto type=value.text("type");
    if(type=="text")return string_field(value,"text");
    if(type=="image"||type=="audio")return !value.text("mimeType").empty()&&string_field(value,"data")&&valid_base64(value.text("data"));
    if(type=="resource"){auto r=value.find("resource");return r&&resource_content(*r);}
    if(type=="resource_link"&&!prompt)return !value.text("uri").empty()&&!value.text("name").empty();
    return false;
}
void check_tool_result(const Json& result){
    const auto content=result.find("content");
    if(!result.object()||!content||!std::holds_alternative<Json::Array>(content->v))throw std::runtime_error("invalid content");
    for(const auto& item:std::get<Json::Array>(content->v))
        if(!content_block(item,false))throw std::runtime_error("invalid content block");
    if(auto error=result.find("isError");error&&!std::holds_alternative<bool>(error->v))throw std::runtime_error("invalid isError");
    if(auto structured=result.find("structuredContent");structured&&!structured->object())throw std::runtime_error("invalid structured content");
}
void check_prompt_result(const Json& result){
    const auto messages=result.find("messages");
    if(!result.object()||!messages||!std::holds_alternative<Json::Array>(messages->v))throw std::runtime_error("invalid messages");
    for(const auto& message:std::get<Json::Array>(messages->v)){
        auto role=message.text("role");auto content=message.find("content");
        if((role!="user"&&role!="assistant")||!content||!content_block(*content,true))throw std::runtime_error("invalid prompt message");
    }
}
bool older(const std::string& s){return s==legacy||s=="2025-06-18"||s=="2025-03-26"||s=="2024-11-05";}
}
Json text_result(std::string s,bool error){return obj({{"content",arr({obj({{"type","text"},{"text",std::move(s)}})})},{"isError",error}});}
Server::Server(std::string name,std::string version):name_(std::move(name)),version_(std::move(version)){
    if(name_.empty()||version_.empty()||name_.size()>256||version_.size()>128||!valid_utf8(name_)||!valid_utf8(version_))throw std::invalid_argument("invalid server identity");
}
void Server::add_tool(std::string name,std::string desc,Json schema,Handler handler){
    if(name.empty()||name.size()>128||!std::all_of(name.begin(),name.end(),[](unsigned char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.';})||!schema.object()||schema.text("type")!="object"||!handler)throw std::invalid_argument("invalid tool");
    if(cooperative_.contains(name))throw std::invalid_argument("duplicate tool");
    if(frozen_||tools_.size()+cooperative_.size()>=1024)throw std::logic_error("tool registry closed or full");
    check_input_schema(schema);
    Tool t{obj({{"name",name},{"description",std::move(desc)},{"inputSchema",std::move(schema)}}),std::move(handler)};
    if(dump(t.definition).size()>16384)throw std::invalid_argument("tool definition too large");
    if(!tools_.emplace(std::move(name),std::move(t)).second)throw std::invalid_argument("duplicate tool");
}
void Server::add_cancellable_tool(std::string name,std::string desc,Json schema,CancellableHandler handler){
    if(name.empty()||name.size()>128||!std::all_of(name.begin(),name.end(),[](unsigned char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.';})||!schema.object()||schema.text("type")!="object"||!handler)throw std::invalid_argument("invalid tool");
    if(tools_.contains(name))throw std::invalid_argument("duplicate tool");
    if(frozen_||tools_.size()+cooperative_.size()>=1024)throw std::logic_error("tool registry closed or full");
    check_input_schema(schema);
    CooperativeTool t{obj({{"name",name},{"description",std::move(desc)},{"inputSchema",std::move(schema)}}),std::make_shared<CancellableHandler>(std::move(handler))};
    if(dump(t.definition).size()>16384)throw std::invalid_argument("tool definition too large");
    if(!cooperative_.emplace(std::move(name),std::move(t)).second)throw std::invalid_argument("duplicate tool");
}
void Server::add_resource(std::string uri,std::string name,std::string desc,std::string text,std::string mime){
    add_resource_content(std::move(uri),std::move(name),std::move(desc),std::move(text),std::move(mime),false);
}
void Server::add_binary_resource(std::string uri,std::string name,std::string desc,std::string bytes,std::string mime){
    add_resource_content(std::move(uri),std::move(name),std::move(desc),std::move(bytes),std::move(mime),true);
}
void Server::add_resource_content(std::string uri,std::string name,std::string desc,std::string value,std::string mime,bool binary){
    if(frozen_||resources_.size()>=1024)throw std::logic_error("resource registry closed or full");
    if(uri.empty()||uri.size()>2048||uri.find(':')==std::string::npos||name.empty()||mime.empty()||value.size()>262144||(!binary&&!valid_utf8(value)))throw std::invalid_argument("invalid resource");
    Resource r{obj({{"uri",uri},{"name",std::move(name)},{"description",std::move(desc)},{"mimeType",mime}}),
        obj({{"uri",uri},{"mimeType",std::move(mime)},{binary?"blob":"text",binary?base64(value):std::move(value)}})};
    if(dump(r.definition).size()>16384||dump(r.content).size()>512*1024)throw std::invalid_argument("resource too large");
    if(!resources_.emplace(std::move(uri),std::move(r)).second)throw std::invalid_argument("duplicate resource");
}
void Server::add_prompt(std::string name,std::string desc,Json args,Handler handler){
    if(frozen_||prompts_.size()>=1024)throw std::logic_error("prompt registry closed or full");
    if(name.empty()||name.size()>128||!handler||!std::holds_alternative<Json::Array>(args.v))throw std::invalid_argument("invalid prompt");
    std::map<std::string,bool> names;
    for(const auto& arg:std::get<Json::Array>(args.v)){
        auto n=arg.text("name");auto required=arg.find("required");
        if(n.empty()||!names.emplace(n,true).second||(required&&!std::holds_alternative<bool>(required->v)))throw std::invalid_argument("invalid prompt argument");
    }
    Tool t{obj({{"name",name},{"description",std::move(desc)},{"arguments",std::move(args)}}),std::move(handler)};
    if(dump(t.definition).size()>16384)throw std::invalid_argument("prompt definition too large");
    if(!prompts_.emplace(std::move(name),std::move(t)).second)throw std::invalid_argument("duplicate prompt");
}
std::optional<Json> Server::process(const Json& q,PreparedDispatch* deferred){
    const auto* id=q.find("id");
    if(!q.object()||q.text("jsonrpc")!="2.0"||q.text("method").empty()||(id&&!id_ok(*id)))return err(nullptr,-32600,"Invalid Request");
    auto m=q.text("method");
    Json empty=obj();auto p=q.find("params");if(!p)p=&empty;
    if(!p->object())return id?std::optional<Json>(err(*id,-32602,"Invalid params")):std::nullopt;
    auto meta=p->find("_meta");
    auto pv=meta?meta->find(meta_version):nullptr;
    if(id&&meta&&!meta->object())return err(*id,-32602,"Invalid metadata object");
    if(!id){
        if(m=="notifications/initialized"&&era_==Era::legacy)ready_=true;
        return std::nullopt;
    }
    auto info=obj({{"name",name_},{"version",version_}});
    auto capabilities=obj({{"tools",obj()}});
    if(!resources_.empty())capabilities.as_object()["resources"]=obj();
    if(!prompts_.empty())capabilities.as_object()["prompts"]=obj();
    auto response=[request_id=*id,m,info](Json result,bool is_modern){
        if(is_modern){
            result.as_object()["resultType"]="complete";result.as_object()["_meta"]=obj({{meta_server,info}});
            if(m=="server/discover"||m=="tools/list"||m=="prompts/list"||m=="resources/list"||m=="resources/templates/list"||m=="resources/read"){
                result.as_object()["ttlMs"]=0;result.as_object()["cacheScope"]="private";
            }
        }
        return obj({{"jsonrpc","2.0"},{"id",request_id},{"result",std::move(result)}});
    };
    if(m=="initialize"){
        if(pv)return err(*id,-32601,"Legacy initialization is not a modern method");
        if(era_!=Era::none)return err(*id,-32600,"Connection already initialized");
        auto v=p->text("protocolVersion");
        auto caps=p->find("capabilities");auto ci=p->find("clientInfo");
        if(v.empty()||!caps||!caps->object()||!ci||!ci->object()||ci->text("name").empty()||ci->text("version").empty())return err(*id,-32602,"Invalid initialize params");
        era_=Era::legacy;
        return response(obj({{"protocolVersion",older(v)?v:std::string(legacy)},{"capabilities",capabilities},{"serverInfo",info}}),false);
    }
    if(pv){
        if(!pv->string()||!meta->object())return err(*id,-32602,"Invalid protocol metadata");
        if(pv->str()!=modern)return err(*id,-32022,"Unsupported protocol version",obj({{"supported",supported()},{"requested",pv->str()}}));
        auto caps=meta->find(meta_caps);
        if(!caps||!caps->object())return err(*id,-32602,"Client capabilities required");
        auto ci=meta->find("io.modelcontextprotocol/clientInfo");
        if(ci&&(!ci->object()||ci->text("name").empty()||ci->text("version").empty()))return err(*id,-32602,"Invalid client information");
        if(era_==Era::legacy)return err(*id,-32600,"Connection uses legacy lifecycle");
        era_=Era::modern;
        if(m=="server/discover")return response(obj({{"supportedVersions",supported()},{"capabilities",capabilities}}),true);
    }else if(era_==Era::modern||era_==Era::none)return err(*id,-32602,"Protocol metadata or initialize required");
    bool is_modern=era_==Era::modern;
    if(!is_modern&&!ready_&&m!="ping")return err(*id,-32600,"Initialization not completed");
    if(m=="ping")return response(obj(),is_modern);
    if(m=="tools/list"){
        Json::Array a;for(const auto& [k,t]:tools_)a.push_back(t.definition);
        for(const auto& [k,t]:cooperative_)a.push_back(t.definition);
        std::sort(a.begin(),a.end(),[](const Json& a,const Json& b){return a.text("name")<b.text("name");});
        auto result=page(*p,m,"tools",a);
        if(!result)return err(*id,-32602,"Invalid cursor");
        return response(std::move(*result),is_modern);
    }
    if(m=="resources/list"||m=="resources/templates/list"||m=="prompts/list"){
        Json::Array a;
        if(m=="resources/list")for(const auto& [k,r]:resources_)a.push_back(r.definition);
        if(m=="prompts/list")for(const auto& [k,r]:prompts_)a.push_back(r.definition);
        auto result=page(*p,m,m=="resources/list"?"resources":m=="prompts/list"?"prompts":"resourceTemplates",a);
        if(!result)return err(*id,-32602,"Invalid cursor");
        return response(std::move(*result),is_modern);
    }
    if(m=="resources/read"){
        auto uri=p->text("uri");auto it=resources_.find(uri);
        if(uri.empty())return err(*id,-32602,"URI required");
        if(it==resources_.end())return err(*id,is_modern?-32602:-32002,"Resource not found");
        return response(obj({{"contents",arr({it->second.content})}}),is_modern);
    }
    if(m=="prompts/get"){
        auto it=prompts_.find(p->text("name"));auto args=p->find("arguments");if(!args)args=&empty;
        if(it==prompts_.end()||!args->object())return err(*id,-32602,"Invalid prompt parameters");
        const auto& defs=std::get<Json::Array>(it->second.definition.find("arguments")->v);
        for(const auto& [k,v]:args->as_object()){
            if(!v.string()||std::none_of(defs.begin(),defs.end(),[&](const Json& d){return d.text("name")==k;}))return err(*id,-32602,"Unexpected prompt argument");
        }
        for(const auto& d:defs){auto r=d.find("required");if(r&&std::get<bool>(r->v)&&!args->find(d.text("name")))return err(*id,-32602,"Missing prompt argument");}
        try{auto result=it->second.handler(*args);check_prompt_result(result);return response(std::move(result),is_modern);}
        catch(const std::exception&){return err(*id,-32603,"Prompt generation failed");}
    }
    if(m=="tools/call"){
        auto name=p->text("name");auto t=tools_.find(name);auto args=p->find("arguments");if(!args)args=&empty;
        if(name.empty()||!args->object())return err(*id,-32602,"Invalid tool parameters");
        auto coop=cooperative_.find(name);
        if(coop!=cooperative_.end()){
            if(!matches_input_schema(*coop->second.definition.find("inputSchema"),*args))return response(text_result("Arguments do not match the tool schema",true),is_modern);
            auto run=[handler=coop->second.handler,arguments=*args,response,is_modern](std::stop_token token){
                try{
                    auto result=(*handler)(arguments,token);
                    check_tool_result(result);
                    return response(std::move(result),is_modern);
                }catch(...){return response(text_result("Tool execution failed",true),is_modern);}
            };
            if(!deferred)return run({});
            RequestId key;
            if(id->string())key=id->str();
            else{
                const auto& s=std::get<Number>(id->v).lexeme;std::int64_t n=0;
                auto parsed=std::from_chars(s.data(),s.data()+s.size(),n);
                if(parsed.ec!=std::errc{}||parsed.ptr!=s.data()+s.size())return err(*id,-32602,"Deferred numeric ID outside signed 64-bit range");
                key=n;
            }
            auto job=[run=std::move(run),request_id=*id](std::stop_token token){
                try{return dump(run(token));}
                catch(...){return dump(err(request_id,-32603,"Internal error"));}
            };
            deferred->id=std::move(key);
            deferred->job=std::move(job);
            return std::nullopt;
        }
        if(t==tools_.end())return err(*id,-32602,"Unknown tool");
        if(!matches_input_schema(*t->second.definition.find("inputSchema"),*args))return response(text_result("Arguments do not match the tool schema",true),is_modern);
        try{auto result=t->second.handler(*args);check_tool_result(result);
            return response(std::move(result),is_modern);
        }
        catch(const std::exception&){return response(text_result("Tool execution failed",true),is_modern);}
    }
    return err(*id,-32601,"Method not found");
}
PreparedDispatch Server::prepare(std::string_view line){
    frozen_=true;
    PreparedDispatch prepared;
    Json q;
    try{q=parse(line);}catch(const std::exception&){prepared.immediate=dump(err(nullptr,-32700,"Parse error"));return prepared;}
    try{
        auto reply=process(q,&prepared);
        if(reply)prepared.immediate=dump(*reply);
        return prepared;
    }catch(const std::exception&){
        PreparedDispatch failed;
        auto id=q.find("id");
        if(id)failed.immediate=dump(err(id_ok(*id)?*id:Json{},-32603,"Internal error"));
        return failed;
    }
}
std::optional<std::string> Server::dispatch(std::string_view line){
    frozen_=true;
    Json q;
    try{q=parse(line);}catch(const std::exception&){return dump(err(nullptr,-32700,"Parse error"));}
    try{auto r=process(q);if(r)return dump(*r);return std::nullopt;}
    catch(const std::exception&){auto id=q.find("id");if(!id)return std::nullopt;return dump(err(id_ok(*id)?*id:Json{},-32603,"Internal error"));}
}
}
