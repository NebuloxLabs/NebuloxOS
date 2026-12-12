#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace game_favorites {

class Store {
public:
    explicit Store(std::string path);

    bool readable() const { return readable_; }
    bool contains(std::uint64_t title) const;
    bool toggle(std::uint64_t title);

private:
    std::string path_;
    std::vector<std::uint64_t> games_;
    bool readable_ = false;
    bool hasPrimary_ = false;
};

} // namespace game_favorites
