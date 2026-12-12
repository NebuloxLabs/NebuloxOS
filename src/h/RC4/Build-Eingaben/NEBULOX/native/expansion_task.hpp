#pragma once

#include <switch.h>
#include <atomic>
#include <functional>
#include <utility>

namespace expansion {
class Task {
public:
    using Completion = std::function<void()>;
    using Job = std::function<Completion()>;
    Task() = default;
    Task(const Task&) = delete;
    Task& operator=(const Task&) = delete;
    ~Task() { close(); }

    bool busy() const { return active_; }
    bool start(Job job) {
        if (active_) return false;
        job_ = std::move(job);
        done_.store(false, std::memory_order_relaxed);
        if (R_FAILED(threadCreate(&thread_, run, this, nullptr, 0x20000, 0x33, -2))) {
            job_ = {};
            return false;
        }
        if (R_FAILED(threadStart(&thread_))) {
            threadClose(&thread_);
            job_ = {};
            return false;
        }
        active_ = true;
        return true;
    }
    void poll() {
        if (!active_ || !done_.load(std::memory_order_acquire)) return;
        close();
        auto completion = std::move(completion_);
        if (completion) completion();
    }

private:
    static void run(void* argument) {
        auto& task = *static_cast<Task*>(argument);
        task.completion_ = task.job_();
        task.done_.store(true, std::memory_order_release);
    }
    void close() {
        if (!active_) return;
        threadWaitForExit(&thread_);
        threadClose(&thread_);
        active_ = false;
        job_ = {};
    }

    Thread thread_{};
    std::atomic<bool> done_{false};
    bool active_ = false;
    Job job_;
    Completion completion_;
};
}
