#include "kariadel/executor.hpp"
#include "kariadel/mcp.hpp"
#include <atomic>
#include <chrono>
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace kariadel;
using namespace std::chrono_literals;
void require(bool v){if(!v)throw std::runtime_error("executor assertion failed");}
RequestId number(std::int64_t n){return RequestId(n);}
Completion next(RequestExecutor& e){
    auto r=e.wait_for(5s);require(r.has_value());return std::move(*r);
}
int main(){
    bool rejected=false;
    try{RequestExecutor invalid(0,2);}catch(const std::invalid_argument&){rejected=true;}
    require(rejected);
    {
        std::promise<void> started,other_started;
        auto ready=started.get_future(),other_ready=other_started.get_future();
        std::atomic<bool> release=false,observed=false,queued_ran=false;
        RequestExecutor executor(2,3);
        require(executor.submit(number(1),[&](std::stop_token stop){
            started.set_value();
            while(!stop.stop_requested())std::this_thread::sleep_for(1ms);
            observed=true;
            return std::string("must be suppressed");
        })==SubmitStatus::accepted);
        require(ready.wait_for(5s)==std::future_status::ready);
        require(executor.submit(std::string("1"),[&](std::stop_token stop){
            other_started.set_value();
            while(!release&&!stop.stop_requested())std::this_thread::sleep_for(1ms);
            return std::string("independent");
        })==SubmitStatus::accepted);
        require(other_ready.wait_for(5s)==std::future_status::ready);
        require(executor.submit(number(1),[](std::stop_token){return std::string{};})==SubmitStatus::duplicate);
        require(executor.submit(number(3),[&](std::stop_token){queued_ran=true;return std::string{};})==SubmitStatus::accepted);
        require(executor.submit(number(4),[](std::stop_token){return std::string{};})==SubmitStatus::full);
        require(!executor.cancel(number(999)));
        require(executor.cancel(number(3)));
        require(executor.cancel(number(1)));
        require(!executor.cancel(number(1)));
        release=true;
        int cancelled=0,succeeded=0;
        for(int i=0;i<3;++i){
            auto result=next(executor);
            if(result.status==CompletionStatus::cancelled){++cancelled;require(result.response.empty());}
            else{require(result.status==CompletionStatus::succeeded&&result.id==RequestId(std::string("1"))&&result.response=="independent");++succeeded;}
        }
        require(cancelled==2&&succeeded==1&&observed&&!queued_ran);
        require(!executor.cancel(number(1)));
        require(executor.submit(number(1),[](std::stop_token)->std::string{throw std::runtime_error("fixture");})==SubmitStatus::accepted);
        require(next(executor).status==CompletionStatus::failed);
        require(executor.submit(number(2),[](std::stop_token){return std::string(1024*1024+1,'x');})==SubmitStatus::accepted);
        require(next(executor).status==CompletionStatus::failed);
        require(!executor.poll());
        executor.close();require(executor.submit(number(1),[](std::stop_token){return std::string{};})==SubmitStatus::closed);
    }
    {
        RequestExecutor a(1,1),b(1,1);
        require(a.submit(number(1),[](std::stop_token stop){while(!stop.stop_requested())std::this_thread::sleep_for(1ms);return std::string{};})==SubmitStatus::accepted);
        require(b.submit(number(1),[](std::stop_token){return std::string("other connection");})==SubmitStatus::accepted);
        require(a.cancel(number(1)));require(next(a).status==CompletionStatus::cancelled);
        require(next(b).response=="other connection");
    }
    // Completion/cancel races: exactly one outcome, never a reply if cancel wins.
    {
        RequestExecutor executor(4,8);
        for(int i=0;i<500;++i){
            require(executor.submit(number(i),[](std::stop_token){return std::string("done");})==SubmitStatus::accepted);
            bool cancelled=executor.cancel(number(i));auto r=next(executor);
            require(r.id==number(i));
            require(cancelled?(r.status==CompletionStatus::cancelled&&r.response.empty()):(r.status==CompletionStatus::succeeded&&r.response=="done"));
            require(!executor.poll());
        }
    }
    {
        RequestExecutor executor(2,4);
        for(int i=0;i<4;++i)require(executor.submit(number(i),[](std::stop_token stop){
            while(!stop.stop_requested())std::this_thread::sleep_for(1ms);return std::string("discard");
        })==SubmitStatus::accepted);
        executor.close();
        for(int i=0;i<4;++i)require(next(executor).status==CompletionStatus::cancelled);
    }
    // The connection owner validates MCP frames before any tool enters the pool.
    for(bool modern:{false,true}){
        std::promise<void> started;
        auto ready=started.get_future();
        std::atomic<int> invoked=0;
        std::atomic<bool> observed=false;
        Server server("Cooperative fixture","1");
        server.add_cancellable_tool("wait","Synthetic cancellable job",obj({{"type","object"},{"additionalProperties",false}}),
            [&](const Json&,std::stop_token stop){
                ++invoked;started.set_value();
                while(!stop.stop_requested())std::this_thread::sleep_for(1ms);
                observed=true;return text_result("cancelled output");
            });
        server.add_cancellable_tool("quick","Synthetic fast job",obj({{"type","object"}}),
            [](const Json&,std::stop_token){return text_result("quick");});
        RequestExecutor executor(2,4);
        Json meta=obj({{"io.modelcontextprotocol/protocolVersion","2026-07-28"},
                      {"io.modelcontextprotocol/clientCapabilities",obj()}});
        auto frame=[&](int id,std::string method,Json params){
            if(modern)params.as_object()["_meta"]=meta;
            return dump(obj({{"jsonrpc","2.0"},{"id",id},{"method",std::move(method)},{"params",std::move(params)}}));
        };
        if(modern){
            auto discovery=server.prepare(frame(1,"server/discover",obj()));
            require(discovery.immediate.has_value()&&!discovery.job);
        }else{
            auto initialized=server.prepare(frame(1,"initialize",obj({{"protocolVersion","2025-11-25"},{"capabilities",obj()},{"clientInfo",obj({{"name","fixture"},{"version","1"}})}})));
            require(initialized.immediate.has_value()&&!initialized.job);
            require(!server.prepare(R"({"jsonrpc":"2.0","method":"notifications/initialized"})").immediate);
        }
        auto bad=server.prepare(frame(2,"tools/call",obj({{"name","wait"},{"arguments",obj({{"unexpected",true}})}})));
        require(bad.immediate.has_value()&&!bad.job&&invoked==0);
        auto slow=server.prepare(frame(3,"tools/call",obj({{"name","wait"}})));
        require(slow.id==number(3)&&slow.job&&!slow.immediate&&invoked==0);
        require(executor.submit(*slow.id,std::move(slow.job))==SubmitStatus::accepted);
        require(ready.wait_for(5s)==std::future_status::ready);
        auto fast=server.prepare(frame(4,"tools/call",obj({{"name","quick"}})));
        require(fast.id==number(4)&&fast.job&&!fast.immediate);
        require(executor.submit(*fast.id,std::move(fast.job))==SubmitStatus::accepted);
        auto result=next(executor);
        require(result.id==number(4)&&result.status==CompletionStatus::succeeded);
        auto reply=parse(result.response);require(reply.find("result")!=nullptr);
        require(!modern||reply.find("result")->text("resultType")=="complete");
        require(server.prepare(frame(5,"ping",obj())).immediate.has_value());
        require(executor.cancel(number(3)));
        auto cancelled=next(executor);
        require(cancelled.id==number(3)&&cancelled.status==CompletionStatus::cancelled&&cancelled.response.empty()&&observed&&invoked==1);
    }
    std::cout<<"Bounded executor: parallel jobs, typed IDs, cancellation, isolation, 500 races and shutdown passed\n";
}
