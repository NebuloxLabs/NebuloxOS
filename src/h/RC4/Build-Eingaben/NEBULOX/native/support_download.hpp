#pragma once

#include "sd_paths.hpp"
#include <array>
#include <atomic>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>
#include <switch.h>

namespace support_download {

inline constexpr const char* Directory = nebulox::sd::Downloads;

struct Asset {
    const char* url;
    const char* fileName;
    std::size_t size;
    const char* sha256;
};

enum class State { Idle, Running, Saved, AlreadyPresent, StorageError, NetworkError, VerificationFailed, Canceled };

enum class ReleaseStatus { Found, NotFound, NetworkError, InvalidResponse };
struct Release {
    ReleaseStatus status = ReleaseStatus::NetworkError;
    std::string tag;
};
bool validRepository(std::string_view repo);
Release latestRelease(const std::string& repo);
std::vector<std::uint8_t> fetchHomeAsset(std::string url, std::size_t limit,
                                        std::atomic_uint* percent = nullptr);
enum class ReleaseComparison { Newer, CurrentOrOlder, Unknown };
ReleaseComparison compareRelease(std::string_view latest, std::string_view installed);

class Worker {
public:
    ~Worker();

    bool start(const Asset& asset);
    void cancel();
    bool busy() const;
    State state() const;
    unsigned percent() const;

private:
    static void run(void* context);
    void join();

    Thread thread_{};
    bool started_ = false;
    std::string url_;
    std::string fileName_;
    std::size_t size_ = 0;
    std::array<u8, 32> digest_{};
    std::atomic<State> state_{State::Idle};
    std::atomic_bool canceled_{false};
    std::atomic_uint percent_{0};
};

} // namespace support_download
