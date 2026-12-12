#pragma once
#include "kariadel/json.hpp"
#include <functional>
#include <optional>
namespace kariadel {
class Server {
public:
    using Handler=std::function<Json(const Json&)>;
    Server(std::string name,std::string version);
    void add_tool(std::string name,std::string description,Json input_schema,Handler handler);
    void add_resource(std::string uri,std::string name,std::string description,std::string text,std::string mime="text/plain");
    void add_prompt(std::string name,std::string description,Json arguments,Handler handler);
    std::optional<std::string> dispatch(std::string_view line);
private:
    struct Tool {Json definition;Handler handler;};
    std::map<std::string,Tool> tools_;
    struct Resource {Json definition;Json content;};
    std::map<std::string,Resource> resources_;
    std::map<std::string,Tool> prompts_;
    std::string name_,version_;
    enum class Era{none,legacy,modern};
    Era era_=Era::none;
    bool ready_=false;
    bool frozen_=false;
    std::optional<Json> process(const Json& request);
};
Json text_result(std::string text,bool error=false);
}
