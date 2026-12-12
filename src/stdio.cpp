#include "kariadel/stdio.hpp"
#include <atomic>
#include <charconv>
#include <iostream>
#include <mutex>
#include <set>
#include <thread>
namespace kariadel {
namespace {
std::optional<RequestId> key(const Json* id){
    if(!id)return {};
    if(id->string()&&id->str().size()<=1024)return RequestId(id->str());
    if(!id->number())return {};
    const auto& s=std::get<Number>(id->v).lexeme;std::int64_t n=0;
    auto p=std::from_chars(s.data(),s.data()+s.size(),n);
    if(p.ec!=std::errc{}||p.ptr!=s.data()+s.size())return {};
    return RequestId(n);
}
Json wire_id(const RequestId& id){
    if(auto n=std::get_if<std::int64_t>(&id))return Number{std::to_string(*n)};
    return std::get<std::string>(id);
}
std::string error(Json id,int code,const char* msg){
    return dump(obj({{"jsonrpc","2.0"},{"id",std::move(id)},{"error",obj({{"code",code},{"message",msg}})}}));
}
}
int serve_stdio(Server& server,std::istream& input,std::ostream& output,std::size_t workers,std::size_t capacity){
    RequestExecutor executor(workers,capacity);
    std::mutex wire;
    std::set<RequestId> outstanding;
    std::atomic<bool> stopping=false,failed=false;
    // All writes and outstanding-ID retirement share one lock. A slow reader
    // can backpressure writes; this adapter does not interrupt blocked stream I/O.
    auto write_locked=[&](const std::string& line){
        if(failed)return;
        try{output<<line<<'\n'<<std::flush;if(!output)failed=true;}
        catch(...){failed=true;}
    };
    auto deliver=[&](Completion item){
        std::lock_guard lock(wire);
        if(item.status==CompletionStatus::succeeded)write_locked(item.response);
        else if(item.status==CompletionStatus::failed)write_locked(error(wire_id(item.id),-32603,"Internal error"));
        outstanding.erase(item.id);
    };
    std::thread writer([&]{
        try{
            while(!stopping){
                auto item=executor.wait_for(std::chrono::milliseconds(10));
                if(item)deliver(std::move(*item));
            }
            while(auto item=executor.poll())deliver(std::move(*item));
        }catch(...){failed=true;}
    });
    auto handle=[&](std::string_view frame){
        std::optional<RequestId> id;
        Json q;
        try{q=parse(frame);}catch(...){
            auto p=server.prepare(frame);
            if(p.immediate){std::lock_guard lock(wire);write_locked(*p.immediate);}
            return;
        }
        if(q.object()&&q.text("jsonrpc")=="2.0"){
            id=key(q.find("id"));
            if(!q.find("id")&&q.text("method")=="notifications/cancelled"){
                auto params=q.find("params");
                if(params&&params->object()){
                    if(auto target=key(params->find("requestId")))executor.cancel(*target);
                }
                return;
            }
        }
        if(id){
            std::lock_guard lock(wire);
            // Null ID avoids sending a second response with the active ID.
            if(outstanding.contains(*id)){write_locked(error(nullptr,-32600,"Duplicate active request ID"));return;}
        }
        auto p=server.prepare(frame);
        if(p.immediate){std::lock_guard lock(wire);write_locked(*p.immediate);return;}
        if(!p.job||!p.id)return;
        std::lock_guard lock(wire);
        auto pos=outstanding.insert(*p.id);
        if(!pos.second){write_locked(error(nullptr,-32600,"Duplicate active request ID"));return;}
        try{
            auto status=executor.submit(*p.id,std::move(p.job));
            if(status!=SubmitStatus::accepted){
                outstanding.erase(pos.first);
                write_locked(error(wire_id(*p.id),-32603,"Executor unavailable or at capacity"));
            }
        }catch(...){outstanding.erase(pos.first);write_locked(error(wire_id(*p.id),-32603,"Executor submission failed"));}
    };
    auto previous_tie=input.tie(nullptr);
    try{
        std::string line;line.reserve(4096);bool overflow=false;
        auto flush=[&]{
            if(overflow)handle("{");
            else if(!line.empty())handle(line);
            line.clear();overflow=false;
        };
        for(char c;!failed&&input.get(c);){
            if(c=='\n')flush();
            else if(!overflow){
                if(line.size()==1024*1024){overflow=true;line.clear();}
                else line+=c;
            }
        }
        if(!failed&&(overflow||!line.empty()))flush();
    }catch(...){failed=true;}
    executor.close();
    stopping=true;
    writer.join();
    input.tie(previous_tie);
    return failed?1:0;
}
}
