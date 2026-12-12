#include "management_worker.hpp"

#include <cstdio>
#include <utility>

namespace management {
Worker::~Worker() { cancelCheatPreview(); join(); }

void Worker::join() {
    if (!running_) return;
    threadWaitForExit(&thread_);
    threadClose(&thread_);
    running_ = false;
}

void Worker::start(Section section, std::uint64_t application, std::string installedVersion, unsigned request,
                   std::optional<shared_cheats::Change> change, std::optional<RemovalRequest> removal,
                   std::optional<DataRequest> data, std::optional<shared_cheats::Workflow> workflow,
                   std::optional<mod_manager::Request> mod, std::optional<storage_center::Request> storage) {
    if (active_) return;
    active_ = true;
    done_.store(false, std::memory_order_relaxed);
    section_ = section;
    application_ = application;
    installedVersion_ = std::move(installedVersion);
    cheatChange_ = std::move(change);
    removal_ = std::move(removal);
    data_ = std::move(data);
    workflow_ = std::move(workflow);
    mod_ = std::move(mod);
    storage_ = std::move(storage);
    if (mod_) modProgress_.resetFor(*mod_);
    cancelPreview_.store(false, std::memory_order_relaxed);
    result_ = {request, {}};

    Result rc = threadCreate(&thread_, run, this, nullptr, 0x20000, 0x2C, -2);
    if (R_SUCCEEDED(rc)) {
        rc = threadStart(&thread_);
        if (R_SUCCEEDED(rc)) {
            running_ = true;
            return;
        }
        threadClose(&thread_);
    }
    char message[96]{};
    std::snprintf(message, sizeof(message), "Lesedienst konnte nicht gestartet werden (0x%08X)", rc);
    if (removal_ || storage_) result_.removal = RemovalResult{"Deinstallation konnte nicht gestartet werden", rc};
    else if (data_) result_.dataNotice = message;
    else if (workflow_) result_.cheatWorkflow = shared_cheats::WorkflowResult{{}, message};
    else if (mod_) result_.modReply = mod_manager::Reply{{},{},message,false};
    else result_.report.message = message;
    done_.store(true, std::memory_order_release);
}

void Worker::run(void* context) {
    auto& worker = *static_cast<Worker*>(context);
    if (worker.mod_) {
        worker.result_.modReply = mod_manager::run(*worker.mod_, worker.cancelPreview_, worker.modProgress_);
        worker.mod_.reset();
        worker.done_.store(true, std::memory_order_release);
        return;
    }
    if (worker.workflow_) {
        worker.result_.cheatWorkflow = shared_cheats::runWorkflow(*worker.workflow_, worker.cancelPreview_);
        worker.workflow_.reset();
        worker.done_.store(true, std::memory_order_release);
        return;
    }
    if (worker.storage_) {
        worker.result_.removal = removeStorageContents(*worker.storage_);
        worker.done_.store(true, std::memory_order_release);
        return;
    }
    if (worker.removal_) {
        worker.result_.removal = removeInstalledContent(*worker.removal_);
        worker.done_.store(true, std::memory_order_release);
        return;
    }
    if (worker.data_) worker.result_.dataNotice = changeGameData(*worker.data_);
    switch (worker.section_) {
        case Section::Cheats: {
            std::string notice;
            if (worker.cheatChange_) notice = shared_cheats::apply(*worker.cheatChange_);
            worker.result_.report = cheats(worker.application_);
            worker.result_.report.cheatNotice = std::move(notice);
            break;
        }
        case Section::Updates: worker.result_.report = updates(worker.application_, worker.installedVersion_); break;
        case Section::Saves: worker.result_.report = saves(worker.application_); break;
        case Section::Contents: worker.result_.report = contents(worker.application_); break;
        case Section::Mods: worker.result_.report = mods(worker.application_); break;
        case Section::Overview: worker.result_.report = overview(worker.application_); break;
        case Section::Storage: worker.result_.report.storage = storage_center::scan(); break;
    }
    worker.done_.store(true, std::memory_order_release);
}

std::optional<Worker::Completion> Worker::poll() {
    if (!active_ || !done_.load(std::memory_order_acquire)) return std::nullopt;
    join();
    active_ = false;
    return std::move(result_);
}
} // namespace management
