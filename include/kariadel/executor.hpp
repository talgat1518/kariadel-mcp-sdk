#pragma once
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <variant>

namespace kariadel {
// One executor per trusted logical connection. Numeric and string IDs differ.
using RequestId = std::variant<std::int64_t,std::string>;
enum class SubmitStatus { accepted, duplicate, full, closed, invalid };
enum class CompletionStatus { succeeded, failed, cancelled };
struct Completion {
    RequestId id;
    CompletionStatus status;
    std::string response;
};

// Bounded cooperative executor. Workers never invoke a transport writer.
// Owner drains completions; cancelled jobs must not produce wire replies.
class RequestExecutor {
public:
    using Job = std::function<std::string(std::stop_token)>;
    explicit RequestExecutor(std::size_t workers=2,std::size_t capacity=16);
    ~RequestExecutor();
    RequestExecutor(const RequestExecutor&)=delete;
    RequestExecutor& operator=(const RequestExecutor&)=delete;
    RequestExecutor(RequestExecutor&&)=delete;
    RequestExecutor& operator=(RequestExecutor&&)=delete;
    SubmitStatus submit(RequestId id,Job job);
    bool cancel(const RequestId& id);
    std::optional<Completion> poll();
    std::optional<Completion> wait_for(std::chrono::milliseconds timeout);
    // Owner only; never call from a job or stop callback. Joins workers.
    // A non-cooperative job can delay shutdown. No forced thread termination.
    void close();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
