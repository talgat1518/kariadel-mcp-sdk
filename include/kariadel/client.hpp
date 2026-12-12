#pragma once
#include "kariadel/mcp.hpp"
namespace kariadel {
// Synchronous client over an injected request/response transport.
// The transport sends exactly one JSON-RPC frame and returns one response,
// or no response for a notification. It owns connection lifetime and timeouts.
class Client {
public:
    using Transport=std::function<std::optional<std::string>(std::string_view)>;
    enum class Mode {Legacy,Modern};
    explicit Client(Transport transport,std::string name="KariAdel C++ client",std::string version="0.5.0-alpha");
    Client(const Client&)=delete;
    Client& operator=(const Client&)=delete;
    Client(Client&&)=delete;
    Client& operator=(Client&&)=delete;
    void connect(Mode mode);
    bool connected() const noexcept{return connected_;}
    const Json& server_capabilities() const noexcept{return server_caps_;}
    const Json& server_info() const noexcept{return server_info_;}
    Json request(std::string method,Json params=obj());
    Json list_tools(std::optional<std::string> cursor=std::nullopt);
    Json call_tool(std::string name,Json arguments=obj());
    Json list_resources(std::optional<std::string> cursor=std::nullopt);
    Json read_resource(std::string uri);
    Json list_prompts(std::optional<std::string> cursor=std::nullopt);
    Json get_prompt(std::string name,Json arguments=obj());
    std::string protocol_version() const{return negotiated_;}
private:
    Transport transport_;Json info_;Mode mode_=Mode::Legacy;
    std::string negotiated_;bool connected_=false;bool attempted_=false;int sequence_=0;
    Json server_caps_=obj(),server_info_=obj();
    bool busy_=false;
    void invalidate() noexcept;
    Json send(std::string method,Json params,bool modern);
    Json array_result(std::string method,Json params,const char* field);
};
class RpcError:public std::runtime_error {
public:
    Json error;
    explicit RpcError(Json value):std::runtime_error(value.text("message")),error(std::move(value)){}
};
}
