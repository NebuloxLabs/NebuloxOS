#pragma once

#include "support_install_files.hpp"
#include <atomic>
#include <string>
#include <switch.h>

namespace support_install {

enum class State {
    Idle, Running, Installed, AlreadyPresent, ArchiveMissing, VerificationFailed,
    ContentRejected, SourceArchive, Incompatible, CompatibilityUnknown, StorageError, RolledBack, RecoveryRequired
};

class Worker {
public:
    ~Worker();

    bool start(Module module, const support_download::Asset& asset);
    bool busy() const;
    State state() const;
    const CommitResult* details() const;

private:
    static void run(void* context);
    void join();

    Thread thread_{};
    bool started_ = false;
    Module module_ = Module::Clock;
    const support_download::Asset* asset_ = nullptr;
    std::atomic<State> state_{State::Idle};
    CommitResult details_;
};

} // namespace support_install
