#include "kariadel/executor.hpp"
#include "kariadel/json.hpp"
#include <array>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

namespace kariadel {
namespace {
constexpr std::size_t max_capacity=128;
bool valid_id(const RequestId& id){
    if(auto s=std::get_if<std::string>(&id))return s->size()<=1024&&valid_utf8(*s);
    return true;
}
}
struct RequestExecutor::Impl {
    struct Entry {
        RequestId id;
        Job job;
        std::stop_source stop;
        bool cancelled=false;
        bool done=false;
        CompletionStatus status=CompletionStatus::failed;
        std::string response;
        Entry(RequestId i,Job j):id(std::move(i)),job(std::move(j)){}
    };
    using Ptr=std::shared_ptr<Entry>;
    const std::size_t capacity;
    std::mutex mutex;
    std::condition_variable cv;
    std::map<RequestId,Ptr> active;
    std::deque<Ptr> pending;
    std::vector<std::thread> workers;
    bool closing=false;

    explicit Impl(std::size_t cap):capacity(cap){}
    void work(){
        for(;;){
            Ptr entry;
            bool skip=false;
            {
                std::unique_lock lock(mutex);
                cv.wait(lock,[&]{return closing||!pending.empty();});
                if(pending.empty())return;
                entry=std::move(pending.front());pending.pop_front();
                skip=entry->cancelled;
            }
            CompletionStatus status=CompletionStatus::cancelled;
            std::string response;
            if(!skip){
                try{
                    response=entry->job(entry->stop.get_token());
                    if(response.size()>1024*1024)throw std::runtime_error("response limit");
                    status=CompletionStatus::succeeded;
                }catch(...){status=CompletionStatus::failed;response.clear();}
            }
            // Destroy captured job state outside the executor mutex.
            entry->job={};
            {
                std::lock_guard lock(mutex);
                if(entry->cancelled){status=CompletionStatus::cancelled;response.clear();}
                entry->status=status;
                entry->response=std::move(response);
                entry->done=true;
            }
            cv.notify_all();
        }
    }
    bool has_completion() const{
        for(const auto& [id,e]:active)if(e->done)return true;
        return false;
    }
    std::optional<Completion> take(std::unique_lock<std::mutex>& lock){
        for(auto it=active.begin();it!=active.end();++it){
            auto entry=it->second;
            if(!entry->done)continue;
            Completion result{entry->id,entry->status,std::move(entry->response)};
            active.erase(it);
            lock.unlock();
            return result;
        }
        return std::nullopt;
    }
};
RequestExecutor::RequestExecutor(std::size_t workers,std::size_t capacity){
    if(workers==0||workers>16||capacity<workers||capacity>max_capacity)
        throw std::invalid_argument("invalid executor limits");
    impl_=std::make_unique<Impl>(capacity);
    try{
        impl_->workers.reserve(workers);
        for(std::size_t i=0;i<workers;++i)
            impl_->workers.emplace_back([p=impl_.get()]{p->work();});
    }catch(...){close();throw;}
}
RequestExecutor::~RequestExecutor(){close();}
SubmitStatus RequestExecutor::submit(RequestId id,Job job){
    if(!job||!valid_id(id))return SubmitStatus::invalid;
    auto entry=std::make_shared<Impl::Entry>(std::move(id),std::move(job));
    {
        std::lock_guard lock(impl_->mutex);
        if(impl_->closing)return SubmitStatus::closed;
        if(impl_->active.contains(entry->id))return SubmitStatus::duplicate;
        if(impl_->active.size()>=impl_->capacity)return SubmitStatus::full;
        auto it=impl_->active.emplace(entry->id,entry).first;
        try{impl_->pending.push_back(entry);}
        catch(...){impl_->active.erase(it);throw;}
    }
    impl_->cv.notify_all();
    return SubmitStatus::accepted;
}
bool RequestExecutor::cancel(const RequestId& id){
    Impl::Ptr entry;
    {
        std::lock_guard lock(impl_->mutex);
        auto it=impl_->active.find(id);
        if(it==impl_->active.end()||it->second->done||it->second->cancelled)return false;
        entry=it->second;
        entry->cancelled=true;
    }
    // request_stop may execute user callbacks synchronously; never hold the mutex.
    entry->stop.request_stop();
    return true;
}
std::optional<Completion> RequestExecutor::poll(){
    std::unique_lock lock(impl_->mutex);
    return impl_->take(lock);
}
std::optional<Completion> RequestExecutor::wait_for(std::chrono::milliseconds timeout){
    std::unique_lock lock(impl_->mutex);
    impl_->cv.wait_for(lock,timeout,[&]{return impl_->has_completion()||impl_->closing;});
    return impl_->take(lock);
}
void RequestExecutor::close(){
    if(!impl_)return;
    std::array<Impl::Ptr,max_capacity> stops;
    std::size_t n=0;
    {
        std::lock_guard lock(impl_->mutex);
        impl_->closing=true;
        for(auto& [id,entry]:impl_->active){
            if(!entry->done){
                entry->cancelled=true;
                stops[n++]=entry;
            }
        }
    }
    for(std::size_t i=0;i<n;++i)stops[i]->stop.request_stop();
    impl_->cv.notify_all();
    for(auto& worker:impl_->workers)if(worker.joinable())worker.join();
}
}
