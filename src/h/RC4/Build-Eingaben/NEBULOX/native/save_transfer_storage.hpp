#pragma once

#include "game_data.hpp"
#include "save_transfer_protocol.hpp"

#include <atomic>
#include <functional>
#include <switch.h>

namespace save_transfer {

Result inspectSoftware(std::uint64_t application, std::uint32_t& version);
Result snapshot(std::uint64_t application, const management::SaveKey& source, const std::string& path,
                const std::atomic_bool& cancelled);
Result validateSnapshot(std::uint64_t application, const std::string& path);
Result importSnapshot(const Item& incoming, Mmc source, Mmc target, std::uint64_t application,
                      const management::SaveKey& key, const std::string& path, const std::string& safetyPath,
                      const std::function<bool(const Item&)>& publishSafety);

} // namespace save_transfer
