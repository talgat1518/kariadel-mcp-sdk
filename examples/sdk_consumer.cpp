#include "kariadel/mcp.hpp"
#include <iostream>
#include <stdexcept>
using namespace kariadel;
int main(){
    Server s("SDK consumer","1.0");
    s.add_tool("hello","Say hello",obj({{"type","object"}}),[](const Json&){return text_result("Hello from a separately linked SDK consumer");});
    auto q=s.dispatch(R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"consumer","version":"1"}}})");
    if(!q||!parse(*q).find("result"))return 1;
    if(s.dispatch(R"({"jsonrpc":"2.0","method":"notifications/initialized"})"))return 2;
    q=s.dispatch(R"({"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"hello","arguments":{}}})");
    if(!q||q->find("Hello from a separately linked SDK consumer")==std::string::npos)return 3;
    try{s.add_tool("hello","duplicate",obj({{"type","object"}}),[](const Json&){return obj();});return 4;}catch(const std::logic_error&){}
    RequestExecutor executor(1,2);
    if(executor.submit(RequestId(std::int64_t{1}),[](std::stop_token){return std::string("worker ready");})!=SubmitStatus::accepted)return 5;
    auto completed=executor.wait_for(std::chrono::seconds(5));
    if(!completed||completed->status!=CompletionStatus::succeeded||completed->response!="worker ready")return 6;
    std::cout<<"SDK static link, custom tool registration and worker execution passed\n";
}
