#pragma once
#include "kariadel/json.hpp"
#include "kariadel/executor.hpp"
#include <functional>
#include <optional>
namespace kariadel {
// A single-reader transport can prepare a frame on its owner thread and submit
// an explicitly cooperative tool job to a per-connection RequestExecutor.
// Immediate responses/notifications have no job. The owner serializes output.
struct PreparedDispatch {
    std::optional<std::string> immediate;
    std::optional<RequestId> id;
    RequestExecutor::Job job;
};
class Server {
public:
    using Handler=std::function<Json(const Json&)>;
    using CancellableHandler=std::function<Json(const Json&,std::stop_token)>;
    Server(std::string name,std::string version);
    void add_tool(std::string name,std::string description,Json input_schema,Handler handler);
    void add_cancellable_tool(std::string name,std::string description,Json input_schema,CancellableHandler handler);
    void add_resource(std::string uri,std::string name,std::string description,std::string text,std::string mime="text/plain");
    void add_prompt(std::string name,std::string description,Json arguments,Handler handler);
    std::optional<std::string> dispatch(std::string_view line);
    PreparedDispatch prepare(std::string_view line);
private:
    struct Tool {Json definition;Handler handler;};
    struct CooperativeTool {Json definition;std::shared_ptr<CancellableHandler> handler;};
    std::map<std::string,CooperativeTool> cooperative_;
    std::map<std::string,Tool> tools_;
    struct Resource {Json definition;Json content;};
    std::map<std::string,Resource> resources_;
    std::map<std::string,Tool> prompts_;
    std::string name_,version_;
    enum class Era{none,legacy,modern};
    Era era_=Era::none;
    bool ready_=false;
    bool frozen_=false;
    std::optional<Json> process(const Json& request,PreparedDispatch* deferred=nullptr);
};
Json text_result(std::string text,bool error=false);
}
