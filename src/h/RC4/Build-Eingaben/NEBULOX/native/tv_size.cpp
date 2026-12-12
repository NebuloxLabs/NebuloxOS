#include "tv_size.hpp"

namespace tv_size {
namespace {

struct SettingsSession {
    Result result = setsysInitialize();
    ~SettingsSession() { if (R_SUCCEEDED(result)) setsysExit(); }
};

bool docked() { return appletGetOperationMode() == AppletOperationMode_Console; }

bool supported(int percent) { return percent >= Minimum && percent <= Default; }

} // namespace

Outcome read() {
    if (!docked()) return {Status::NotDocked};
    const SettingsSession session;
    if (R_FAILED(session.result)) return {Status::ServiceError, Default, session.result, "initialize"};
    SetSysTvSettings settings{};
    const auto rc = setsysGetTvSettings(&settings);
    if (R_FAILED(rc)) return {Status::ServiceError, Default, rc, "read"};
    if (settings.underscan > Default - Minimum)
        return {Status::UnsupportedValue, Default, 0, "read", settings.underscan};
    return {Status::Ok, Default - static_cast<int>(settings.underscan), 0, "read", settings.underscan};
}

Outcome save(int expected, int percent) {
    if (!supported(expected) || !supported(percent)) return {Status::UnsupportedValue};
    if (!docked()) return {Status::NotDocked};
    const SettingsSession session;
    if (R_FAILED(session.result)) return {Status::ServiceError, Default, session.result, "initialize"};
    SetSysTvSettings settings{};
    auto rc = setsysGetTvSettings(&settings);
    if (R_FAILED(rc)) return {Status::ServiceError, Default, rc, "read"};
    const auto before = settings.underscan;
    const auto wanted = static_cast<u32>(Default - percent);
    if (!docked()) return {Status::NotDocked, Default, 0, "mode-changed", before};
    if (before == wanted) return {Status::Ok, percent, 0, "unchanged", before, before};
    if (before != static_cast<u32>(Default - expected)) return {Status::Changed, Default, 0, "conflict", before};

    // The setter takes the complete record. Preserve the latest values of all other fields.
    settings.underscan = wanted;
    rc = setsysSetTvSettings(&settings);
    if (R_FAILED(rc)) return {Status::ServiceError, Default, rc, "write", before};
    SetSysTvSettings verified{};
    rc = setsysGetTvSettings(&verified);
    if (R_FAILED(rc)) return {Status::Unconfirmed, Default, rc, "readback", before};
    if (verified.underscan != wanted) return {Status::Unconfirmed, Default, 0, "readback", before, verified.underscan};
    return {Status::Ok, percent, 0, "readback", before, verified.underscan};
}

} // namespace tv_size
