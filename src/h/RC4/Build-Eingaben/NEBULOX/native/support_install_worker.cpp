#include "support_install_worker.hpp"
#include "home_session.hpp"
#include <utility>

namespace support_install {
namespace {

State planResult(PlanStatus status) {
    switch (status) {
        case PlanStatus::ArchiveMissing: return State::ArchiveMissing;
        case PlanStatus::VerificationFailed: return State::VerificationFailed;
        case PlanStatus::SourceArchive: return State::SourceArchive;
        case PlanStatus::ContentRejected: return State::ContentRejected;
        case PlanStatus::StorageError: return State::StorageError;
        case PlanStatus::Ready: return State::Running;
    }
    return State::StorageError;
}

State missionCompatibility() {
    const auto hos = hosversionGet();
    if (hos != MAKEHOSVERSION(23, 0, 0) && hos != MAKEHOSVERSION(23, 0, 1) &&
        hos != MAKEHOSVERSION(23, 5, 0)) {
        native_home::logLifecycle("mission-compatibility", "unsupported-hos=0x%08X", hos);
        return State::Incompatible;
    }
    // Same read-only Exosphère version item as System Health and Daybreak.
    u64 value = 0;
    auto result = splInitialize();
    if (R_SUCCEEDED(result)) {
        result = splGetConfig(static_cast<SplConfigItem>(65000), &value);
        splExit();
    }
    const auto atmosphere = static_cast<u32>(value >> 40);
    native_home::logLifecycle("mission-compatibility", "hos=0x%08X atmosphere=0x%06X rc=0x%08X",
                              hos, atmosphere, result);
    if (R_FAILED(result) || !atmosphere) return State::CompatibilityUnknown;
    return atmosphere >= 0x010C02 ? State::Running : State::Incompatible;
}

State commitResult(CommitStatus status) {
    switch (status) {
        case CommitStatus::Installed: return State::Installed;
        case CommitStatus::AlreadyPresent: return State::AlreadyPresent;
        case CommitStatus::Failed: return State::StorageError;
        case CommitStatus::RolledBack: return State::RolledBack;
        case CommitStatus::RecoveryRequired: return State::RecoveryRequired;
    }
    return State::StorageError;
}

} // namespace

Worker::~Worker() { join(); }

bool Worker::start(Module module, const support_download::Asset& asset) {
    if (busy()) return false;
    join();
    module_ = module;
    asset_ = &asset;
    details_ = {};
    state_.store(State::Running, std::memory_order_release);
    auto rc = threadCreate(&thread_, run, this, nullptr, 0x20000, 0x2C, -2);
    if (R_SUCCEEDED(rc)) {
        rc = threadStart(&thread_);
        if (R_SUCCEEDED(rc)) {
            started_ = true;
            return true;
        }
        threadClose(&thread_);
    }
    details_.failure = {"worker", "thread", rc, {}, nullptr};
    native_home::logLifecycle("module-install-thread", "module=%d rc=0x%08X", static_cast<int>(module), rc);
    state_.store(State::StorageError, std::memory_order_release);
    return false;
}

bool Worker::busy() const { return state() == State::Running; }
State Worker::state() const { return state_.load(std::memory_order_acquire); }

const CommitResult* Worker::details() const {
    return busy() ? nullptr : &details_;
}

void Worker::join() {
    if (!started_) return;
    threadWaitForExit(&thread_);
    threadClose(&thread_);
    started_ = false;
}

void Worker::run(void* context) {
    auto& self = *static_cast<Worker*>(context);
    std::vector<Entry> plan;
    const auto planned = buildPlan(self.module_, *self.asset_, plan, &self.details_.failure);
    native_home::logLifecycle("module-install-plan", "module=%d status=%d files=%zu",
                              static_cast<int>(self.module_), static_cast<int>(planned), plan.size());
    if (planned != PlanStatus::Ready) {
        self.state_.store(planResult(planned), std::memory_order_release);
        return;
    }
    if (self.module_ == Module::Mission) {
        const auto compatibility = missionCompatibility();
        if (compatibility != State::Running) {
            self.state_.store(compatibility, std::memory_order_release);
            return;
        }
    }
    auto result = installFiles(self.module_, plan);
    native_home::logLifecycle("module-install-result", "module=%d status=%d backup=%s verified=%d",
                              static_cast<int>(self.module_), static_cast<int>(result.status), result.backupDir.c_str(),
                              result.backupVerified);
    const auto state = commitResult(result.status);
    self.details_ = std::move(result);
    self.state_.store(state, std::memory_order_release);
}

} // namespace support_install
