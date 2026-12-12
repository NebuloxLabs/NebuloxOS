#pragma once

// NEBULOX_8E2J_LIVE_CHEAT_READER
// Read-only Atmosphere dmnt:cht interface.

#include <switch.h>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <string>
#include <algorithm>
#include <cstring>
#include "nebulox_AtmosphereCheatMetadata.hpp"

namespace nebulox::livecheats {

struct CheatDefinition {
    char readable_name[0x40];
    u32 num_opcodes;
    u32 opcodes[0x100];
};

struct CheatEntry {
    bool enabled;
    u8 padding[3];
    u32 cheat_id;
    CheatDefinition definition;
};

static_assert(sizeof(CheatDefinition) == 0x444,
              "Unexpected Atmosphere CheatDefinition size");

static_assert(sizeof(CheatEntry) == 0x44C,
              "Unexpected Atmosphere CheatEntry size");

static_assert(offsetof(CheatEntry, cheat_id) == 4,
              "Unexpected cheat_id offset");

static_assert(offsetof(CheatEntry, definition) == 8,
              "Unexpected definition offset");

struct LiveCheat {
    u32 id = 0;
    bool enabled = false;
    std::string name;
    u32 opcode_count = 0;
    // NEBULOX_8E3R_OPCODE_SNAPSHOT
    std::vector<u32> opcodes;
};

struct Snapshot {
    Result result = 0;
    bool success = false;
    u64 title_id = 0;
    u64 process_id = 0;
    u64 reported_count = 0;
    std::vector<LiveCheat> cheats;
};

inline Snapshot Read(u64 expected_title_id) {
    Snapshot out;

    if(expected_title_id == 0)
        return out;

    Service service = {};

    Result rc = smGetService(&service, "dmnt:cht");
    if(R_FAILED(rc)) {
        out.result = rc;
        return out;
    }

    bool has_process = false;

    rc = serviceDispatchOut(
        &service, 65000, has_process
    );

    if(R_FAILED(rc) || !has_process) {
        out.result = rc;
        serviceClose(&service);
        return out;
    }

    nebulox::buildid::DmntCheatProcessMetadata meta = {};

    rc = serviceDispatchOut(
        &service,
        65002,
        meta
    );

    if(R_FAILED(rc) ||
       !nebulox::buildid::IsValidDmntMetadata(
           meta, expected_title_id
       )) {
        out.result = rc;
        serviceClose(&service);
        return out;
    }

    out.title_id = meta.title_id;
    out.process_id = meta.process_id;

    u64 count = 0;

    rc = serviceDispatchOut(
        &service, 65200, count
    );

    if(R_FAILED(rc)) {
        out.result = rc;
        serviceClose(&service);
        return out;
    }

    out.reported_count = count;

    // Limit each IPC read to a small bounded batch.
    constexpr size_t BatchSize = 8;
    constexpr u64 MaxEntries = 128;

    if(count > MaxEntries) {
        serviceClose(&service);
        return out;
    }

    for(u64 offset = 0; offset < count; offset += BatchSize) {
        const size_t batch_count = static_cast<size_t>(
            std::min<u64>(BatchSize, count - offset)
        );

        std::vector<CheatEntry> entries(batch_count);
        u64 returned = 0;

        rc = serviceDispatchInOut(
            &service,
            65201,
            offset,
            returned,
            .buffer_attrs = {
                SfBufferAttr_Out |
                SfBufferAttr_HipcMapAlias
            },
            .buffers = {{
                entries.data(),
                entries.size() * sizeof(CheatEntry)
            }}
        );

        if(R_FAILED(rc) || returned > batch_count) {
            out.result = rc;
            serviceClose(&service);
            return out;
        }

        for(size_t i = 0; i < returned; ++i) {
            const auto &entry = entries[i];

            const size_t length = strnlen(
                entry.definition.readable_name,
                sizeof(entry.definition.readable_name)
            );

            // NEBULOX_8E2J_SNAPSHOT_GUARD
            if(entry.definition.num_opcodes > 0x100) {
                serviceClose(&service);
                return out;
            }

            LiveCheat cheat;
            cheat.id = entry.cheat_id;
            cheat.enabled = entry.enabled;
            cheat.name.assign(
                entry.definition.readable_name,
                length
            );
            cheat.opcode_count =
                entry.definition.num_opcodes;

            // NEBULOX_8E3R_OPCODE_SNAPSHOT
            cheat.opcodes.assign(
                entry.definition.opcodes,
                entry.definition.opcodes +
                    entry.definition.num_opcodes
            );

            out.cheats.push_back(std::move(cheat));
        }

        if(returned != batch_count) {
            serviceClose(&service);
            return out;
        }
    }

    // Verify that the attached process did not change.
    bool still_active = false;
    rc = serviceDispatchOut(&service, 65000, still_active);

    if(R_FAILED(rc) || !still_active) {
        out.result = rc;
        serviceClose(&service);
        return out;
    }

    nebulox::buildid::DmntCheatProcessMetadata final_meta = {};
    rc = serviceDispatchOut(&service, 65002, final_meta);

    if(R_FAILED(rc) ||
       final_meta.process_id != out.process_id ||
       final_meta.title_id != out.title_id ||
       !nebulox::buildid::IsValidDmntMetadata(
           final_meta, expected_title_id
       )) {
        out.result = rc;
        serviceClose(&service);
        return out;
    }

    serviceClose(&service);

    out.success = true;
    return out;
}

} // namespace nebulox::livecheats
