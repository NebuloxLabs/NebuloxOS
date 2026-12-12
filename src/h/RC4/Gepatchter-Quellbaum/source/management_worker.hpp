#pragma once

#include "management.hpp"

#include <atomic>
#include <optional>
#include <switch.h>

namespace management {
class Worker {
public:
    struct Completion {
        unsigned request = 0;
        Report report;
        std::optional<RemovalResult> removal = {};
        std::optional<std::string> dataNotice = {};
        std::optional<shared_cheats::WorkflowResult> cheatWorkflow = {};
        std::optional<mod_manager::Reply> modReply = {};
    };

    Worker() = default;
    ~Worker();
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;

    bool busy() const { return active_; }
    const mod_manager::Progress& modProgress() const { return modProgress_; }
    void start(Section section, std::uint64_t application, std::string installedVersion, unsigned request,
               std::optional<shared_cheats::Change> change = {},
               std::optional<RemovalRequest> removal = {}, std::optional<DataRequest> data = {},
               std::optional<shared_cheats::Workflow> workflow = {},
               std::optional<mod_manager::Request> mod = {}, std::optional<storage_center::Request> storage = {});
    void cancelCheatPreview() { cancelPreview_.store(true, std::memory_order_relaxed); }
    std::optional<Completion> poll();

private:
    Thread thread_{};
    std::atomic<bool> done_{false};
    bool active_ = false;
    bool running_ = false;
    Section section_ = Section::Overview;
    std::uint64_t application_ = 0;
    std::string installedVersion_;
    std::optional<shared_cheats::Change> cheatChange_;
    std::optional<RemovalRequest> removal_;
    std::optional<DataRequest> data_;
    std::optional<shared_cheats::Workflow> workflow_;
    std::optional<mod_manager::Request> mod_;
    std::optional<storage_center::Request> storage_;
    mod_manager::Progress modProgress_;
    std::atomic_bool cancelPreview_{false};
    Completion result_;

    static void run(void* context);
    void join();
};
} // namespace management
