#include "launch_feedback.hpp"
#include "sd_paths.hpp"

#include <cstdio>
#include <switch.h>

namespace launch_feedback {
namespace {
std::string marker() {
    return std::string(nebulox::sd::layout().logs) + "/pending-game-launch-v1";
}
}

void remember(std::uint64_t title) {
    if (!title || !nebulox::sd::ensureDirectory(nebulox::sd::layout().logs)) return;
    const auto path = marker();
    auto* file = std::fopen(path.c_str(), "wb");
    if (!file) return;
    const Pending value{title, armTicksToNs(armGetSystemTick())};
    const bool wrote = std::fwrite(&value, sizeof(value), 1, file) == 1;
    const bool closed = std::fclose(file) == 0;
    if (!wrote || !closed) std::remove(path.c_str());
}

std::uint64_t takeUnconfirmed(std::uint64_t suspendedTitle) {
    const auto path = marker();
    auto* file = std::fopen(path.c_str(), "rb");
    if (!file) return 0;
    Pending value{};
    const bool valid = std::fread(&value, sizeof(value), 1, file) == 1 &&
                       std::fgetc(file) == EOF && !std::ferror(file);
    std::fclose(file);
    if (std::remove(path.c_str()) != 0 || !valid) return 0;
    return unconfirmed(value, armTicksToNs(armGetSystemTick()), suspendedTitle) ? value.title : 0;
}

} // namespace launch_feedback
