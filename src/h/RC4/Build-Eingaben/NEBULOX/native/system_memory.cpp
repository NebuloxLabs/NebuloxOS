#include "system_memory.hpp"

#include <array>
#include <cstdio>

namespace system_memory {
namespace {

bool bundledMenuHasPermission() {
    // The full release pairs the NSO with the uLaunch 1.2.6 ECS metadata.
    // libnx's NSO syscall hints alone do not describe the actual capabilities.
    auto* file = std::fopen("sdmc:/ulaunch/bin/uMenu/main.npdm", "rb");
    if (!file) return false;
    bool supported = true;
    constexpr std::array offsets{0x314L, 0x3B4L};
    constexpr u32 ExpectedSvcMask = 0x9F97FFEF;
    for (long offset : offsets) {
        u32 capability = 0;
        if (std::fseek(file, offset, SEEK_SET) != 0 ||
            std::fread(&capability, sizeof(capability), 1, file) != 1 || capability != ExpectedSvcMask) {
            supported = false;
            break;
        }
    }
    std::fclose(file);
    return supported;
}

} // namespace

Sample read() {
    static const bool supported = hosversionAtLeast(5, 0, 0) && bundledMenuHasPermission();
    if (!supported)
        return {0, 0, MAKERESULT(Module_Libnx, LibnxError_NotFound)};
    return sample([](u64* value, bool used, unsigned pool) {
        return svcGetSystemInfo(value, used ? SystemInfoType_UsedPhysicalMemorySize :
                            SystemInfoType_TotalPhysicalMemorySize, INVALID_HANDLE, pool);
    });
}

} // namespace system_memory
