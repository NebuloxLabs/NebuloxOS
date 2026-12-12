#pragma once

#include "storage_center.hpp"
#include <switch.h>
#include <vector>

namespace storage_center {

inline constexpr size_t MaxFiles = 256;
inline constexpr size_t MaxMetadata = 1024 * 1024;
inline constexpr Result Invalid = MAKERESULT(Module_Libnx, LibnxError_BadInput);

inline bool userId(u64 id) {
    return (id >> 56) == 1 && id >= 0x0100000000010000ULL;
}
inline bool localStorage(u8 id) {
    return id == NcmStorageId_SdCard || id == NcmStorageId_BuiltInUser;
}
inline bool userType(u8 type) {
    return type >= NcmContentMetaType_Application && type <= NcmContentMetaType_DataPatch;
}

struct Metadata {
    u64 owner = 0;
    Digest digest{};
    std::vector<NcmContentInfo> files;
};

Result loadMetadata(NcmContentMetaDatabase& db, const NcmContentMetaKey& key, Metadata& out);

} // namespace storage_center
