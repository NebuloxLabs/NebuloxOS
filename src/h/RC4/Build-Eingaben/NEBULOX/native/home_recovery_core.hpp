#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace home_recovery {

using Bytes = std::vector<std::uint8_t>;
using Digest = std::array<std::uint8_t, 32>;
inline constexpr auto Root = "/NEBULOX/install-backups/home-recovery-v1";
inline constexpr auto Target = "/ulaunch/bin/uMenu/main";
inline constexpr auto Npdm = "/ulaunch/bin/uMenu/main.npdm";
inline constexpr auto Romfs = "/ulaunch/bin/uMenu/romfs.bin";
inline constexpr auto LegacyPending = "/NEBULOX/install-backups/home-update.pending";
inline constexpr std::size_t MaxHome = 16 * 1024 * 1024;

enum class Kind { Missing, File, Error };
struct Read { Kind kind; Bytes bytes{}; };
struct FileHash {
    Kind kind;
    std::size_t size = 0;
    Digest digest{};
    bool nso = false;
};
#ifdef NEBULOX_RECOVERY_BENCH_BLOCK
inline constexpr std::size_t StreamBlock = NEBULOX_RECOVERY_BENCH_BLOCK;
#else
inline constexpr std::size_t StreamBlock = 16 * 1024;
#endif

class Storage {
public:
    virtual ~Storage() = default;
    virtual Read read(std::string_view path, std::size_t max) = 0;
    virtual bool create(std::string_view path, std::span<const std::uint8_t> bytes) = 0;
    virtual FileHash hashFile(std::string_view path, std::size_t limit) = 0;
    // Create a new destination. A failed copy may leave a partial private file.
    virtual bool copyFile(std::string_view from, std::string_view to, std::size_t limit) = 0;
    virtual bool remove(std::string_view path) = 0;
    virtual bool move(std::string_view from, std::string_view to) = 0; // Destination must be absent.
    virtual bool commit() = 0;
    virtual Digest digest(std::span<const std::uint8_t> bytes) = 0;
};

enum class Status { Idle, RebootRequired, BootTrial, Confirmed, Restored, Manual };
struct Report {
    Status status;
    const char* reason;
    std::string transaction{};
    std::string backupSha256{};
    std::string basis{};
    std::string target{};
};

Report inspect(Storage& storage);
Report install(Storage& storage, std::span<const std::uint8_t> home, std::span<const std::uint8_t> signedHeader,
               std::string_view basis, std::string_view target,
               const Digest& expectedNpdm, const Digest& expectedRomfs);
Report startup(Storage& storage);
Report beforeHome(Storage& storage);
Report confirm(Storage& storage, std::string_view bootTrial);
// Offline repair requires a known-good hash obtained independently of the card.
Report restoreOffline(Storage& storage, std::string_view expectedOldHash, std::string_view transaction);
std::string hex(const Digest& digest);

} // namespace home_recovery
