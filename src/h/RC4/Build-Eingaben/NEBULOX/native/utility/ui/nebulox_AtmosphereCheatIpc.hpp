#pragma once

// NEBULOX_FUNCTION14G5_ATMOSPHERE_IPC
// Read-only IPC: HasCheatProcess + GetCheatProcessMetadata.
// No force attach, no memory access, no cheat modifications.

#include <switch.h>
#include <string>
#include "nebulox_AtmosphereCheatMetadata.hpp"

namespace nebulox::buildid {

enum class DmntProbeStatus {
    ServiceUnavailable,
    NoCheatProcess,
    QueryFailed,
    TitleMismatch,
    InvalidMetadata,
    Verified
};

struct DmntProbeResult {
    DmntProbeStatus status =
        DmntProbeStatus::ServiceUnavailable;

    Result service_result = 0;
    // NEBULOX_8E1R_PROCESS_DIAGNOSTIC: read-only IPC state.
    bool service_connected = false;
    bool has_cheat_process = false;
    u64 process_id = 0;
    u64 title_id = 0;

    std::string build_id;
    std::string message;
};

inline DmntProbeResult ProbeAtmosphereCheatBuildId(
    u64 expected_title_id
) {
    DmntProbeResult out;

    if(expected_title_id == 0) {
        out.status = DmntProbeStatus::InvalidMetadata;
        out.message = "INVALID TITLE ID";
        return out;
    }

    Service service = {};

    Result rc = smGetService(&service, "dmnt:cht");

    if(R_FAILED(rc)) {
        out.service_result = rc;
        out.message = "DMNT SERVICE UNAVAILABLE";
        return out;
    }

    out.service_connected = true;
    bool has_process = false;

    rc = serviceDispatchOut(
        &service,
        65000,
        has_process
    );

    if(R_FAILED(rc)) {
        out.status = DmntProbeStatus::QueryFailed;
        out.service_result = rc;
        out.message = "DMNT PROCESS QUERY FAILED";
        serviceClose(&service);
        return out;
    }

    out.has_cheat_process = has_process;
    if(!has_process) {
        out.status = DmntProbeStatus::NoCheatProcess;
        out.message = "NO ACTIVE CHEAT PROCESS";
        serviceClose(&service);
        return out;
    }

    DmntCheatProcessMetadata metadata = {};

    rc = serviceDispatchOut(
        &service,
        DmntGetCheatProcessMetadataCommand,
        metadata
    );

    serviceClose(&service);

    if(R_FAILED(rc)) {
        out.status = DmntProbeStatus::QueryFailed;
        out.service_result = rc;
        out.message = "DMNT METADATA QUERY FAILED";
        return out;
    }

    out.process_id = metadata.process_id;
    out.title_id = metadata.title_id;

    if(metadata.title_id != expected_title_id) {
        out.status = DmntProbeStatus::TitleMismatch;
        out.message = "ACTIVE TITLE DOES NOT MATCH";
        return out;
    }

    if(!IsValidDmntMetadata(
        metadata,
        expected_title_id
    )) {
        out.status = DmntProbeStatus::InvalidMetadata;
        out.message = "INVALID MAIN NSO METADATA";
        return out;
    }

    out.status = DmntProbeStatus::Verified;
    out.build_id = FormatDmntBuildId(metadata);
    out.message = "MAIN NSO BUILD ID VERIFIED";

    return out;
}

} // namespace nebulox::buildid
