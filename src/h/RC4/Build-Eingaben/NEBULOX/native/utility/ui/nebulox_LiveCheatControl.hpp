#pragma once

// NEBULOX_8E2K_LIVE_CHEAT_CONTROL
// Explicit user action required.
// No automatic toggles.

#include <switch.h>
#include <ui/nebulox_LiveCheatReader.hpp>
#include <ui/nebulox_LiveOpcodeMatch.hpp>
#include <ui/nebulox_AtmosphereCheatIpc.hpp>

#include <string>
#include <cstring>

namespace nebulox::livecheats {

enum class ToggleStatus {
    Success,
    AlreadyDesired,
    ReadFailed,
    IdentityMismatch,
    CheatMissing,
    CheatMismatch,
    IpcFailed,
    VerifyFailed
};

struct ToggleResult {
    ToggleStatus status = ToggleStatus::ReadFailed;
    Result ipc_result = 0;
    bool enabled = false;
};

inline ToggleResult SetEnabled(
    u64 expected_title_id,
    const std::string &expected_build_id,
    u32 expected_cheat_id,
    const std::string &expected_name,
    bool desired_enabled,
    const std::vector<u32> *expected_opcodes = nullptr,
    u64 expected_process_id = 0
) {
    ToggleResult out;

    // Cheat ID 0 is protected by Atmosphere.
    if(expected_cheat_id == 0)
        return out;

    // Read current live snapshot.
    const auto before = Read(expected_title_id);

    if(!before.success ||
       (expected_process_id && before.process_id != expected_process_id))
        return out;

    // Validate exact Build ID against Atmosphere.
    const auto probe =
        nebulox::buildid::ProbeAtmosphereCheatBuildId(
            expected_title_id
        );

    if(probe.status !=
       nebulox::buildid::DmntProbeStatus::Verified) {
        out.status = ToggleStatus::IdentityMismatch;
        return out;
    }

    const auto actual_build_id = probe.build_id;

    if(actual_build_id != expected_build_id ||
       probe.process_id != before.process_id) {
        out.status = ToggleStatus::IdentityMismatch;
        return out;
    }

    bool found = false;
    LiveCheat target;

    for(const auto &cheat : before.cheats) {
        if(cheat.id == expected_cheat_id) {
            found = true;
            target = cheat;
            break;
        }
    }

    if(!found) {
        out.status = ToggleStatus::CheatMissing;
        return out;
    }

    if(target.name != expected_name ||
       target.opcode_count == 0) {
        out.status = ToggleStatus::CheatMismatch;
        return out;
    }

    // NEBULOX_FIX7_56B_NO_UNVERIFIED_EARLY_SUCCESS
    // Do not return AlreadyDesired before validating the exact
    // expected opcode sequence on the same dmnt service below.

    // NEBULOX_8E2K_IPC_TOGGLE
    // Only an explicit caller may reach this write operation.
    Service service = {};

    Result rc = smGetService(&service, "dmnt:cht");

    if(R_FAILED(rc)) {
        out.status = ToggleStatus::IpcFailed;
        out.ipc_result = rc;
        return out;
    }

    auto close_service = [&]() {
        serviceClose(&service);
    };

    // Revalidate process identity immediately before toggling.
    bool active = false;
    rc = serviceDispatchOut(&service, 65000, active);

    if(R_FAILED(rc) || !active) {
        out.status = ToggleStatus::IdentityMismatch;
        out.ipc_result = rc;
        close_service();
        return out;
    }

    nebulox::buildid::DmntCheatProcessMetadata meta = {};

    rc = serviceDispatchOut(&service, 65002, meta);

    if(R_FAILED(rc) ||
       !nebulox::buildid::IsValidDmntMetadata(
           meta, expected_title_id
       ) ||
       meta.process_id != before.process_id ||
       nebulox::buildid::FormatDmntBuildId(meta) !=
           expected_build_id) {
        out.status = ToggleStatus::IdentityMismatch;
        out.ipc_result = rc;
        close_service();
        return out;
    }

    // Read the exact cheat again, on the same service.
    CheatEntry current = {};

    rc = serviceDispatchIn(
        &service,
        65202,
        expected_cheat_id,
        .buffer_attrs = {
            SfBufferAttr_Out |
            SfBufferAttr_HipcMapAlias |
            SfBufferAttr_FixedSize
        },
        .buffers = {{
            &current,
            sizeof(current)
        }}
    );

    if(R_FAILED(rc)) {
        out.status = ToggleStatus::CheatMissing;
        out.ipc_result = rc;
        close_service();
        return out;
    }

    const size_t name_length = strnlen(
        current.definition.readable_name,
        sizeof(current.definition.readable_name)
    );

    const std::string current_name(
        current.definition.readable_name,
        name_length
    );

    if(current.cheat_id != expected_cheat_id ||
       current_name != expected_name ||
       current.definition.num_opcodes == 0 ||
       current.definition.num_opcodes > 0x100) {
        out.status = ToggleStatus::CheatMismatch;
        close_service();
        return out;
    }

    // NEBULOX_8E2N_STRICT_OPCODE_GUARD
    // Verify the exact loaded opcode sequence before any write.
    if(expected_opcodes != nullptr) {
        const auto &expected = *expected_opcodes;
        const u32 count = current.definition.num_opcodes;

        if(expected.empty() ||
           expected.size() != count ||
           count > 0x100) {
            out.status = ToggleStatus::CheatMismatch;
            close_service();
            return out;
        }

        for(u32 i = 0; i < count; ++i) {
            if(current.definition.opcodes[i] != expected[i]) {
                out.status = ToggleStatus::CheatMismatch;
                close_service();
                return out;
            }
        }
    }

    if(current.enabled == desired_enabled) {
        out.status = ToggleStatus::AlreadyDesired;
        out.enabled = desired_enabled;
        close_service();
        return out;
    }

    // Atmosphere command 65203 toggles the current state.
    rc = serviceDispatchIn(
        &service,
        65203,
        expected_cheat_id
    );

    if(R_FAILED(rc)) {
        out.status = ToggleStatus::IpcFailed;
        out.ipc_result = rc;
        close_service();
        return out;
    }

    // Read back the actual state.
    CheatEntry verified = {};

    rc = serviceDispatchIn(
        &service,
        65202,
        expected_cheat_id,
        .buffer_attrs = {
            SfBufferAttr_Out |
            SfBufferAttr_HipcMapAlias |
            SfBufferAttr_FixedSize
        },
        .buffers = {{
            &verified,
            sizeof(verified)
        }}
    );

    if(R_FAILED(rc)) {
        out.status = ToggleStatus::VerifyFailed;
        out.ipc_result = rc;
        close_service();
        return out;
    }

    // Ensure the process has not changed after the write.
    nebulox::buildid::DmntCheatProcessMetadata final_meta = {};

    rc = serviceDispatchOut(&service, 65002, final_meta);

    close_service();

    if(R_FAILED(rc) ||
       !nebulox::buildid::IsValidDmntMetadata(
           final_meta, expected_title_id
       ) ||
       final_meta.process_id != before.process_id ||
       nebulox::buildid::FormatDmntBuildId(final_meta) !=
           expected_build_id ||
       verified.cheat_id != expected_cheat_id ||
       verified.enabled != desired_enabled) {
        out.status = ToggleStatus::VerifyFailed;
        out.ipc_result = rc;
        return out;
    }

    out.status = ToggleStatus::Success;
    out.enabled = verified.enabled;
    return out;
}

} // namespace nebulox::livecheats
