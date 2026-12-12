#pragma once

#include "save_transfer.hpp"

namespace save_transfer {

struct Outgoing {
    Item item;
    std::string path;
};

class Transport {
public:
    Transport(const std::atomic_bool& stop, std::atomic<std::uint64_t>& count, std::atomic<std::uint64_t>& total,
              PairApproval& approval, PairAttempts& attempts)
        : stop_(stop), count_(count), total_(total), approval_(approval), attempts_(attempts) {}
    Completion completion() const { return completion_; }
    std::vector<std::string> discover();
    std::string send(Mmc mmc, const std::string& address, const std::string& code, const std::vector<Outgoing>& files);
    std::string receive(Mmc mmc, const std::string& inbox, Ticket& ticket, std::atomic_bool& ready);
private:
    const std::atomic_bool& stop_;
    std::atomic<std::uint64_t>& count_;
    std::atomic<std::uint64_t>& total_;
    PairApproval& approval_;
    PairAttempts& attempts_;
    Completion completion_ = Completion::None;
};

} // namespace save_transfer
