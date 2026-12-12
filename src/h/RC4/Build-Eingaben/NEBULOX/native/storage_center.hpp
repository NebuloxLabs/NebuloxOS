#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace storage_center {

using ContentId = std::array<std::uint8_t, 16>;
using Digest = std::array<std::uint8_t, 32>;

struct Selection {
    std::uint64_t id = 0;
    std::uint64_t owner = 0;
    std::uint32_t version = 0;
    std::uint8_t type = 0;
    std::uint8_t storage = 0;
    Digest digest{};
    bool operator==(const Selection&) const = default;
};

enum class Status { Installed, Incomplete, Missing, Fragment, Unverified, RecordOnly };
enum class BaseState { Unknown, Local, MountedCard, RememberedCard, Incomplete, Missing };
enum class Filter { All, Games, Updates, Dlc, Apps, Unassigned };
enum class Sort { Largest, Smallest, Name, NameReverse, Base, Update, Dlc };

struct File {
    ContentId id;
    std::uint64_t bytes;
};

struct Item {
    Selection selection;
    Status status = Status::Unverified;
    std::string name;
    std::string displayVersion;
    std::vector<File> present;
    std::uint64_t bytes = 0;
    bool measured = false;
    bool ownerInstalled = false;
    bool ownershipConflict = false;
    bool versionKnown = true;
    BaseState base = BaseState::Unknown;
    bool demo = false;
    bool game = false;
    bool canRemove = false;
};

struct Artwork {
    std::uint64_t owner;
    std::vector<std::uint8_t> jpeg;
};

struct Volume {
    std::uint8_t id;
    std::uint64_t total = 0;
    std::uint64_t free = 0;
    std::uint32_t error = 0;
};

struct Totals {
    std::uint64_t base = 0, update = 0, dlc = 0, shared = 0, all = 0;
    unsigned titles = 0, addons = 0;
};

struct Snapshot {
    std::vector<Item> items;
    std::vector<Artwork> artwork;
    std::array<Volume, 2> volumes;
    Totals totals;
    bool complete = false;
    std::uint32_t error = 0;
};

struct Request {
    std::vector<Selection> selection;
    bool whole = false;
};

Snapshot scan(bool loadArtwork = true);
Totals summarize(const std::vector<Item>& items, std::uint64_t owner = 0);
std::vector<std::size_t> browse(const Snapshot& snapshot, Filter filter, Sort sort,
                                std::uint8_t storage, const std::string& query);
std::string hexId(std::uint64_t id);
const char* typeName(std::uint8_t type);
const char* stateName(Status status);
const char* volumeName(std::uint8_t storage);
const char* baseStateName(BaseState state);

} // namespace storage_center
