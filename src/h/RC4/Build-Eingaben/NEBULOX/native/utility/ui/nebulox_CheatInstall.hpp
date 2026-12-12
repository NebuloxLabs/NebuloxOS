#pragma once

// NEBULOX_209T_L13C_SAFE_INSTALL_CONTRACT
// Interface only. No filesystem modifications.

#include <string>
#include <cstddef>

namespace nebulox::cheatinstall {

enum class Status {
    NotStarted,
    Ready,
    NeedsConfirmation,
    Installed,
    AlreadyExists,
    InvalidBuildId,
    UnverifiedBuild,
    InvalidTitleId,
    BackupFailed,
    WriteFailed,
    RestoreFailed,
    Error
};

struct Request {
    std::string title_id;
    std::string build_id;
    std::string content;
    bool user_confirmed = false;
    bool build_verified = false;
};

struct Response {
    Status status = Status::NotStarted;
    std::string message;
    std::string target_path;
};

inline bool IsHex16(const std::string &value) {
    if(value.size() != 16)
        return false;

    for(char c : value) {
        const bool valid =
            (c >= '0' && c <= '9') ||
            (c >= 'A' && c <= 'F') ||
            (c >= 'a' && c <= 'f');

        if(!valid)
            return false;
    }

    return true;
}

inline Response ValidateRequest(const Request &request) {
    Response response;

    if(!IsHex16(request.title_id)) {
        response.status = Status::InvalidTitleId;
        response.message = "INVALID TITLE ID";
        return response;
    }

    if(!IsHex16(request.build_id)) {
        response.status = Status::InvalidBuildId;
        response.message = "INVALID BUILD ID";
        return response;
    }

    if(request.content.empty() ||
       request.content.size() > 512 * 1024) {
        response.status = Status::Error;
        response.message = "INVALID CHEAT CONTENT";
        return response;
    }

    response.target_path =
        "sdmc:/atmosphere/contents/" +
        request.title_id +
        "/cheats/" +
        request.build_id +
        ".txt";

    // NEBULOX_8E2O_VERIFIED_INSTALL_ONLY
    // Never permit automatic installation with an unverified build.
    if(!request.build_verified) {
        response.status = Status::UnverifiedBuild;
        response.message = "BUILD ID NOT VERIFIED";
        return response;
    }

    if(!request.user_confirmed) {
        response.status = Status::NeedsConfirmation;
        response.message = request.build_verified
            ? "CONFIRM CHEAT INSTALL"
            : "BUILD UNVERIFIED - CONFIRM MANUAL INSTALL";
        return response;
    }

    response.status = Status::Ready;
    response.message = request.build_verified
        ? "READY FOR VERIFIED INSTALL"
        : "READY FOR MANUAL INSTALL";

    return response;
}

} // namespace nebulox::cheatinstall
