#include "kariadel/demo.hpp"
#include "httplib.h"
#include <iostream>
#include <charconv>
#include <atomic>
#include <chrono>
#include <thread>
using namespace kariadel;
namespace kariadel {void add_conformance_fixtures(Server& server);}
namespace {
std::string encode64(std::string_view text){
    constexpr auto chars="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for(size_t i=0;i<text.size();i+=3){
        unsigned a=static_cast<unsigned char>(text[i]),b=i+1<text.size()?static_cast<unsigned char>(text[i+1]):0,c=i+2<text.size()?static_cast<unsigned char>(text[i+2]):0;
        out+=chars[a>>2];out+=chars[((a&3)<<4)|(b>>4)];
        out+=i+1<text.size()?chars[((b&15)<<2)|(c>>6)]:'=';
        out+=i+2<text.size()?chars[c&63]:'=';
    }
    return out;
}
void failure(httplib::Response& res,int http,int code,const char* msg,Json id=nullptr){
    res.status=http;
    res.set_content(dump(obj({{"jsonrpc","2.0"},{"id",std::move(id)},{"error",obj({{"code",code},{"message",msg}})}})),"application/json");
}
bool one(const httplib::Request& r,const char* name){return r.get_header_value_count(name)==1;}
bool legacy_version(std::string_view v){return v=="2025-03-26"||v=="2025-06-18"||v=="2025-11-25";}
bool token_contains(std::string_view value,std::string_view needle){
    // Parse media ranges with explicit types; no wildcard assumptions.
    while(!value.empty()){
        auto comma=value.find(',');auto part=value.substr(0,comma);
        auto semi=part.find(';');auto name=part.substr(0,semi);
        while(!name.empty()&&(name.front()==' '||name.front()=='\t'))name.remove_prefix(1);
        while(!name.empty()&&(name.back()==' '||name.back()=='\t'))name.remove_suffix(1);
        if(name==needle)return true;
        if(comma==std::string_view::npos)break;
        value.remove_prefix(comma+1);
    }
    return false;
}
// The HTTP library owns the socket. Poll only from the response-provider
// thread while its DataSink is valid. Each POST owns an independent executor.
void stream_job(httplib::Response& res,PreparedDispatch prepared,Json id){
    res.status=200;
    res.set_header("X-Accel-Buffering","no");
    res.set_chunked_content_provider("text/event-stream",
        [job=std::move(prepared.job),key=*prepared.id,id=std::move(id)](size_t,httplib::DataSink& sink) mutable {
            if(!job||!sink.is_writable())return false;
            // Emit an SSE comment so clients receive the stream before work begins.
            constexpr std::string_view opened=": ready\n\n";
            if(!sink.write(opened.data(),opened.size()))return false;
            try{
                RequestExecutor executor(1,1);
                if(executor.submit(key,std::move(job))!=SubmitStatus::accepted)return false;
                for(;;){
                    if(!sink.is_writable()){
                        executor.cancel(key);
                        return false; // destructor joins; no further messages
                    }
                    auto item=executor.wait_for(std::chrono::milliseconds(20));
                    if(!item)continue;
                    if(!sink.is_writable()||item->status==CompletionStatus::cancelled)return false;
                    std::string response=item->response;
                    if(item->status==CompletionStatus::failed)
                        response=dump(obj({{"jsonrpc","2.0"},{"id",id},{"error",obj({{"code",-32603},{"message","Internal error"}})}}));
                    const auto event="event: message\ndata: "+response+"\n\n";
                    if(!sink.write(event.data(),event.size()))return false;
                    sink.done();
                    return true;
                }
            }catch(...){return false;}
        });
}
}
int main(int argc,char** argv){
    int port=0;
    bool fixtures=argc==2&&std::string_view(argv[1])=="--async-fixtures";
    bool conformance=argc==2&&std::string_view(argv[1])=="--conformance-fixtures";
    if(argc==3&&std::string_view(argv[1])=="--port"){
        auto v=std::string_view(argv[2]);auto r=std::from_chars(v.data(),v.data()+v.size(),port);
        if(r.ec!=std::errc{}||r.ptr!=v.data()+v.size()||port<1024||port>65535){std::cerr<<"Invalid port\n";return 2;}
    }else if(argc!=1&&!fixtures&&!conformance){std::cerr<<"Usage: kariadel-http [--port 18766 | --async-fixtures | --conformance-fixtures]\n";return 2;}
    httplib::Server http;
    http.new_task_queue=[] {return new httplib::ThreadPool(4,4,32);};
    http.set_payload_max_length(1024*1024);
    http.set_read_timeout(5,0);http.set_write_timeout(5,0);
    http.set_keep_alive_max_count(10);http.set_keep_alive_timeout(5);
    if(port==0)port=http.bind_to_any_port("127.0.0.1");
    else if(!http.bind_to_port("127.0.0.1",port))return 1;
    if(port<=0)return 1;
    std::string host="127.0.0.1:"+std::to_string(port);
    http.set_default_headers({{"Cache-Control","no-store"},{"X-Content-Type-Options","nosniff"}});
    http.set_pre_routing_handler([&](const httplib::Request& req,httplib::Response& res){
        // This prototype exposes only deterministic demo data. Reject browser origins
        // other than the endpoint itself and all foreign Host values.
        if(!one(req,"Host")||req.get_header_value("Host")!=host||
           (req.has_header("Origin")&&(!one(req,"Origin")||req.get_header_value("Origin")!="http://"+host))){
            failure(res,403,-32600,"Invalid host or origin");
            return httplib::Server::HandlerResponse::Handled;
        }
        return httplib::Server::HandlerResponse::Unhandled;
    });
    http.Get("/mcp",[](const auto&,auto& res){res.status=405;res.set_header("Allow","POST");});
    http.Delete("/mcp",[](const auto&,auto& res){res.status=405;res.set_header("Allow","POST");});
    // Counters belong only to this opt-in synthetic demo process.
    std::atomic<int> started=0,stopped=0,finished=0;
    http.Post("/mcp",[&](const httplib::Request& req,httplib::Response& res){
        if(!one(req,"Content-Type")||!token_contains(req.get_header_value("Content-Type"),"application/json")){
            failure(res,415,-32600,"JSON content type required");return;
        }
        auto accept=req.get_header_value("Accept");
        if(!one(req,"Accept")||!token_contains(accept,"application/json")||!token_contains(accept,"text/event-stream")){
            failure(res,406,-32600,"Accept must include JSON and SSE");return;
        }
        // This endpoint is deliberately stateless. No MCP session IDs issued.
        if(req.has_header("Mcp-Session-Id")){failure(res,400,-32600,"Session IDs are not supported");return;}
        Json q;
        try{q=parse(req.body);}catch(const std::exception&){failure(res,400,-32700,"Parse error");return;}
        const auto id=q.find("id");Json rid=id?*id:Json{};
        const auto params=q.find("params");const auto meta=params?params->find("_meta"):nullptr;
        const auto body_version=meta?meta->text("io.modelcontextprotocol/protocolVersion"):"";
        auto version=req.get_header_value("Mcp-Protocol-Version");
        auto method=q.text("method");
        bool modern=(!version.empty()&&!legacy_version(version))||!body_version.empty()||req.has_header("Mcp-Method");
        if(req.get_header_value_count("Mcp-Protocol-Version")>1){failure(res,400,-32020,"Duplicate protocol header",rid);return;}
        if(modern){
            if(one(req,"Mcp-Protocol-Version")&&!legacy_version(version)&&body_version.empty()){
                failure(res,400,-32602,"Required protocol metadata missing or invalid",rid);return;
            }
            if(!one(req,"Mcp-Protocol-Version")||version!=body_version||!one(req,"Mcp-Method")||req.get_header_value("Mcp-Method")!=method){
                failure(res,400,-32020,"Protocol or method header mismatch",rid);return;
            }
            if(version!="2026-07-28"){ // Core returns the supported-version detail.
                auto server=demo_server();auto out=server.dispatch(req.body);
                res.status=400;if(out)res.set_content(*out,"application/json");return;
            }
            if(method=="tools/call"||method=="prompts/get"||method=="resources/read"){
                auto expected=params?params->text(method=="resources/read"?"uri":"name"):"";
                auto supplied=req.get_header_value("Mcp-Name");
                if(expected.empty()||!one(req,"Mcp-Name")||
                   (supplied!=expected&&supplied!="=?base64?"+encode64(expected)+"?=")){
                    failure(res,400,-32020,"Name header mismatch",rid);return;
                }
            }
        }else{
            if(version.empty())version="2025-03-26";
            if(!legacy_version(version)){failure(res,400,-32600,"Unsupported legacy HTTP version",rid);return;}
        }
        auto server=demo_server();
        if(conformance)add_conformance_fixtures(server);
        if(fixtures&&modern){
            server.add_cancellable_tool("fixture_wait","Synthetic delay only; no external actions",
                obj({{"type","object"},{"additionalProperties",false}}),[&](const Json&,std::stop_token stop){
                    ++started;
                    auto end=std::chrono::steady_clock::now()+std::chrono::seconds(3);
                    while(std::chrono::steady_clock::now()<end&&!stop.stop_requested())
                        std::this_thread::sleep_for(std::chrono::milliseconds(5));
                    if(stop.stop_requested()){++stopped;return text_result("cancelled");}
                    ++finished;return text_result("fixture finished");
                });
            server.add_tool("fixture_status","Synthetic test counters",
                obj({{"type","object"},{"additionalProperties",false}}),[&](const Json&){
                    auto result=text_result("fixture counters");
                    result.as_object()["structuredContent"]=obj({{"started",started.load()},{"stopped",stopped.load()},{"finished",finished.load()}});
                    return result;
                });
        }
        if(!modern&&method!="initialize"){
            // Compatibility for legacy stateless clients: each request sees the
            // immutable demo registry, never another client's session or state.
            auto init=obj({{"jsonrpc","2.0"},{"id",0},{"method","initialize"},{"params",obj({{"protocolVersion",version},{"capabilities",obj()},{"clientInfo",obj({{"name","legacy HTTP"},{"version","1"}})}})}});
            server.dispatch(dump(init));
            server.dispatch(R"({"jsonrpc":"2.0","method":"notifications/initialized"})");
        }
        auto prepared=server.prepare(req.body);
        if(prepared.job&&prepared.id){
            stream_job(res,std::move(prepared),std::move(rid));return;
        }
        auto response=std::move(prepared.immediate);
        if(!response){res.status=202;return;}
        auto decoded=parse(*response);
        const auto err=decoded.find("error");const auto code=err?err->find("code"):nullptr;
        auto numeric=code&&code->number()?std::get<Number>(code->v).lexeme:"";
        res.status=modern&&numeric=="-32601"?404:
            modern&&(numeric=="-32022"||numeric=="-32602"||numeric=="-32600"||numeric=="-32021")?400:200;
        res.set_content(*response,"application/json");
    });
    std::cout<<"READY http://"<<host<<"/mcp\n"<<std::flush;
    return http.listen_after_bind()?0:1;
}
