#pragma once

// NEBULOX_FUNCTION14G3_ATMOSPHERE_METADATA
// Read-only metadata contract.
// No IPC calls, no process attach, no cheat modification.

#include <switch.h>
#include <cstddef>
#include <cstdint>
#include <string>

namespace nebulox::buildid {

struct DmntMemoryRegionExtents {
    u64 base;
    u64 size;
};

struct DmntCheatProcessMetadata {
    u64 process_id;
    u64 title_id;

    DmntMemoryRegionExtents main_nso_extents;
    DmntMemoryRegionExtents heap_extents;
    DmntMemoryRegionExtents alias_extents;
    DmntMemoryRegionExtents address_space_extents;

    u8 main_nso_build_id[0x20];
};

static_assert(
    sizeof(DmntCheatProcessMetadata) == 0x70,
    "Unexpected Atmosphere metadata size"
);

static_assert(
    offsetof(DmntCheatProcessMetadata, main_nso_build_id) == 0x50,
    "Unexpected Build-ID offset"
);

constexpr u32 DmntGetCheatProcessMetadataCommand = 65002;

inline bool IsValidDmntMetadata(
    const DmntCheatProcessMetadata &metadata,
    u64 expected_title_id
) {
    if(expected_title_id == 0 ||
       metadata.title_id != expected_title_id ||
       metadata.process_id == 0 ||
       metadata.main_nso_extents.base == 0 ||
       metadata.main_nso_extents.size == 0) {
        return false;
    }

    bool nonzero = false;

    for(size_t i = 0; i < 8; ++i) {
        if(metadata.main_nso_build_id[i] != 0)
            nonzero = true;
    }

    return nonzero;
}

inline std::string FormatDmntBuildId(
    const DmntCheatProcessMetadata &metadata
) {
    static constexpr char hex[] = "0123456789ABCDEF";

    std::string result;
    result.reserve(16);

    for(size_t i = 0; i < 8; ++i) {
        const u8 byte = metadata.main_nso_build_id[i];
        result += hex[byte >> 4];
        result += hex[byte & 0x0F];
    }

    return result;
}

} // namespace nebulox::buildid
