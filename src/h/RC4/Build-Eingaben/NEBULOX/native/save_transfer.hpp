#pragma once

#include "game_data.hpp"
#include "save_transfer_protocol.hpp"
#include "save_transfer_pairing.hpp"
#include "save_transfer_progress.hpp"

#include <atomic>
#include <optional>
#include <string>
#include <vector>
#include <switch.h>

namespace save_transfer {

struct Slot {
    std::uint64_t application = 0;
    management::SaveKey key{};
    std::string profile;
    std::uint64_t reservedBytes = 0;
};
struct Inbox {
    Item item;
    std::string path;
    std::optional<management::SaveKey> bound;
    std::optional<Digest> transferDigest;
};
enum class Action { Scan, Discover, Receive, Send, Import, Backup, Restore };
enum class Completion { None, Stored, Confirmed, ReceiptUnknown };
struct Request {
    Action action;
    std::vector<Slot> slots = {};
    Inbox incoming = {};
    std::string address = {};
    std::string code = {};
};
struct Reply {
    Completion completion = Completion::None;
    Mmc mmc = Mmc::Unknown;
    std::string message;
    std::vector<Slot> slots;
    std::vector<Inbox> inbox;
    std::vector<std::string> peers;
    std::vector<std::string> history;
};
struct Ticket {
    std::string address;
    std::array<char, PairSymbols> code{};
};

struct PairApproval {
    std::atomic<std::uint32_t> peer{0};
    std::atomic_bool confirmed{false}, approved{false};
    std::string address() const;
};

class Worker {
public:
    ~Worker();
    bool start(Request request);
    bool busy() const { return running_; }
    void cancel() { cancelled_.store(true); }
    std::optional<Reply> take();
    const Ticket* ticket() const { return ticketReady_.load(std::memory_order_acquire) ? &ticket_ : nullptr; }
    PairPhase pairPhase() const {
        const auto peer = approval_.peer.load();
        return save_transfer::pairPhase(peer != 0, approval_.confirmed.load(), approval_.approved.load());
    }
    std::string pairingPeer() const { return approval_.address(); }
    void confirmPeer() {
        if (pairPhase() == PairPhase::Confirm) approval_.confirmed.store(true);
    }
    std::uint64_t bytes() const { return bytes_.load(std::memory_order_relaxed); }
    std::uint64_t total() const { return total_.load(std::memory_order_relaxed); }
private:
    Thread thread_{};
    bool running_ = false;
    std::atomic_bool done_{false}, cancelled_{false}, ticketReady_{false};
    std::atomic<std::uint64_t> bytes_{0}, total_{0};
    Ticket ticket_;
    PairApproval approval_;
    PairAttempts attempts_;
    Request request_{Action::Scan};
    Reply reply_;
    static void run(void* context);
    void clearSecrets();
};
} // namespace save_transfer
