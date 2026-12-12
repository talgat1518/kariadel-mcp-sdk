#include "kariadel/demo.hpp"
#include "kariadel/stdio.hpp"
#include <atomic>
#include <iostream>
#include <thread>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
using namespace kariadel;
using namespace std::chrono_literals;
int main(int argc,char**){
    if(argc!=1)return 2;
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
    std::atomic<int> started=0,stopped=0,finished=0;
    auto server=demo_server();
    server.add_cancellable_tool("fixture_wait","Synthetic delay only; no external actions",
        obj({{"type","object"},{"additionalProperties",false}}),[&](const Json&,std::stop_token token){
            ++started;
            auto end=std::chrono::steady_clock::now()+3s;
            while(std::chrono::steady_clock::now()<end&&!token.stop_requested())std::this_thread::sleep_for(5ms);
            if(token.stop_requested()){++stopped;return text_result("cancelled");}
            ++finished;return text_result("fixture finished");
        });
    server.add_tool("fixture_status","Synthetic test counters",obj({{"type","object"},{"additionalProperties",false}}),
        [&](const Json&){
            auto result=text_result("fixture counters");
            result.as_object()["structuredContent"]=obj({{"started",started.load()},{"stopped",stopped.load()},{"finished",finished.load()}});
            return result;
        });
    return serve_stdio(server,std::cin,std::cout,2,4);
}
