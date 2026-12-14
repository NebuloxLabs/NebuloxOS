#pragma once
#include "home_recovery_core.hpp"
#include <switch.h>

namespace home_recovery {

class HorizonStorage final : public Storage {
public:
    explicit HorizonStorage(FsFileSystem& fs) : fs_(fs) {}
    Read read(std::string_view path, std::size_t limit) override;
    bool create(std::string_view path, std::span<const std::uint8_t> bytes) override;
    FileHash hashFile(std::string_view path, std::size_t limit) override;
    bool copyFile(std::string_view from, std::string_view to, std::size_t limit) override;
    bool remove(std::string_view path) override;
    bool move(std::string_view from, std::string_view to) override;
    bool commit() override;
    Digest digest(std::span<const std::uint8_t> bytes) override;

private:
    FsFileSystem& fs_;
};
} // namespace home_recovery
