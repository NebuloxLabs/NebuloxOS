#pragma once

#include <array>
#include <optional>

namespace overclock_pin {
enum class Scope { Overclock, Homebrew, FileManager };
enum class Status { Unconfigured, Protected, Unavailable };
enum class Outcome { Accepted, Cancelled, Wrong, Mismatch, Wait, Error };

class Guard {
public:
    explicit Guard(Scope scope = Scope::Overclock) : scope_(scope) {}
    Status status() const;
    Outcome authorize(const char* title = nullptr);
    Outcome configure();
    Outcome unlockSettings(const char* title = nullptr);
    void lockSettings();
    Outcome changeSettingsPin();
    Outcome removeSettingsPin();

private:
    using Verifier = std::array<unsigned char, 32>;
    Scope scope_;
    std::optional<Verifier> settingsVerifier_;
    Outcome verify(bool forSettings, const char* title);
    bool consumeSettingsUnlock();
    unsigned failures_ = 0;
    unsigned cooldown_ = 0;
};
// Central settings and the three legacy credentials share the verifier implementation.
enum class Area : unsigned char { Homebrew, Performance, Files, Fan, Cheats, Updates, Shield, Saves, DeleteSave, Count };
using Mask = unsigned short;
constexpr Mask areaBit(Area area) {
    return static_cast<unsigned>(area) < static_cast<unsigned>(Area::Count)
        ? static_cast<Mask>(1u << static_cast<unsigned>(area)) : 0;
}
static_assert(static_cast<unsigned>(Area::Count) == 9);

inline constexpr Mask HideableAreas = areaBit(Area::Homebrew) | areaBit(Area::Performance) |
    areaBit(Area::Files) | areaBit(Area::Fan) | areaBit(Area::Cheats) | areaBit(Area::DeleteSave);

enum class Visibility { Shown, Pin, Hidden };

struct Policy {
    Status status = Status::Unconfigured;
    Mask selected = 0;
    bool enabled = false;
    Mask hidden = 0;

    bool isHidden(Area area) const { return (hidden & areaBit(area)) != 0; }
    Visibility visibility(Area area) const {
        if (isHidden(area)) return Visibility::Hidden;
        return selected & areaBit(area) ? Visibility::Pin : Visibility::Shown;
    }

    bool requiresPin(Area area) const {
        return status == Status::Unavailable ||
            ((enabled || status == Status::Unconfigured || area == Area::DeleteSave) &&
             (selected & areaBit(area)));
    }
    bool restrictRawAccess() const {
        return hidden || (selected & areaBit(Area::DeleteSave)) || status == Status::Unavailable || (selected && (enabled || status == Status::Unconfigured));
    }
};

class Manager {
public:
    Policy policy() const;
    bool locked(Area area) const;
    bool adminLocked() const;
    bool restrictRawAccess() const;
    Outcome authorize(Area area, const char* title);
    Outcome authorizeAdmin(const char* title);
    Outcome unlockSettings(const char* title);
    void lockSettings();
    Outcome configure(const char* currentTitle, const char* newTitle, const char* confirmTitle);
    Outcome savePolicy(bool enabled, Mask selected, const char* title, std::optional<Mask> hidden = {});

private:
    using SettingsRecord = std::array<unsigned char, 60>;
    std::optional<SettingsRecord> settingsUnlock_;
    bool consumeSettingsUnlock(const SettingsRecord& current);
    unsigned failures_ = 0;
    unsigned cooldown_ = 0;
};

} // namespace overclock_pin
