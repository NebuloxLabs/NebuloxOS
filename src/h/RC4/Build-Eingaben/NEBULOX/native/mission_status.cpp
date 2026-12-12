#include "mission_status.hpp"

#include <switch.h>
#include <array>
#include <cerrno>
#include <cstdio>
#include <sys/stat.h>

namespace mission_control {
namespace {
constexpr u64 MissionControlProgramId = 0x010000000000BD00;
constexpr char ModulePath[] = "sdmc:/atmosphere/contents/010000000000bd00/exefs.nsp";
constexpr char StartupPath[] = "sdmc:/atmosphere/contents/010000000000bd00/flags/boot2.flag";
constexpr std::size_t ReleaseSize = 195248;
constexpr std::array<u8, SHA256_HASH_SIZE> ReleaseHash{
    0xd8, 0x0f, 0xcf, 0xf7, 0x37, 0xb0, 0x77, 0xca, 0xf8, 0xdf, 0x6a, 0xd6, 0x3c, 0xa0, 0x5d, 0x75,
    0x2b, 0x2f, 0x5c, 0x9c, 0x40, 0x99, 0x5c, 0x5e, 0x6d, 0x44, 0xad, 0xcc, 0x73, 0xa0, 0xd9, 0xe1
};

Installation identifyInstallation() {
    auto* file = std::fopen(ModulePath, "rb");
    if (!file) return errno == ENOENT ? Installation::Absent : Installation::Unreadable;
    Sha256Context context{};
    sha256ContextCreate(&context);
    std::array<u8, 4096> buffer{};
    std::size_t total = 0;
    while (total <= ReleaseSize) {
        const auto size = std::fread(buffer.data(), 1, buffer.size(), file);
        if (!size) break;
        sha256ContextUpdate(&context, buffer.data(), size);
        total += size;
    }
    const bool hadError = std::ferror(file);
    std::fclose(file);
    if (hadError) return Installation::Unreadable;
    if (total != ReleaseSize) return Installation::Other;
    std::array<u8, SHA256_HASH_SIZE> hash{};
    sha256ContextGetHash(&context, hash.data());
    return hash == ReleaseHash ? Installation::Release0161 : Installation::Other;
}
} // namespace

ModuleStatus inspectModule() {
    ModuleStatus status;
    status.installation = identifyInstallation();
    struct stat info{};
    status.startupFlag = stat(StartupPath, &info) == 0 && S_ISREG(info.st_mode);

    status.processResult = pmdmntInitialize();
    if (R_SUCCEEDED(status.processResult)) {
        status.processResult = pmdmntGetProcessId(&status.pid, MissionControlProgramId);
        pmdmntExit();
        if (R_FAILED(status.processResult)) status.pid = 0;
    }
    return status;
}

} // namespace mission_control
