#pragma once

#include <array>
#include <string>
#include <string_view>

namespace mission_control {

enum class ValueKind { Toggle, Number, HostName, HostAddress };

struct Option {
    const char* section;
    const char* key;
    const char* label;
    const char* initial;
    ValueKind kind;
    int min = 0;
    int max = 0;
};

inline constexpr std::array Options{
    Option{"general", "enable_rumble", "Vibration", "true", ValueKind::Toggle},
    Option{"general", "enable_motion", "Bewegungssteuerung", "true", ValueKind::Toggle},
    Option{"general", "enable_button_combos", "HOME-/Capture-Kombinationen", "true", ValueKind::Toggle},
    Option{"misc", "analog_trigger_activation_threshold", "Trigger-Schwelle (%)", "50", ValueKind::Number, 0, 100},
    Option{"misc", "dualshock3_enable_usb_pairing", "DualShock 3 · USB-Kopplung", "true", ValueKind::Toggle},
    Option{"misc", "dualshock3_led_mode", "DualShock 3 · LED-Modus", "0", ValueKind::Number, 0, 2},
    Option{"misc", "dualshock4_polling_rate", "DualShock 4 · Abfragerate", "8", ValueKind::Number, 0, 16},
    Option{"misc", "dualshock4_lightbar_brightness", "DualShock 4 · Lichtleiste", "5", ValueKind::Number, 0, 9},
    Option{"misc", "dualsense_lightbar_brightness", "DualSense · Lichtleiste", "5", ValueKind::Number, 0, 9},
    Option{"misc", "dualsense_enable_player_leds", "DualSense · Spieler-LEDs", "true", ValueKind::Toggle},
    Option{"misc", "dualsense_vibration_intensity", "DualSense · Vibrationsstärke", "4", ValueKind::Number, 1, 8},
    Option{"misc", "dualsense_adaptive_trigger_travel", "DualSense · Abzugsweg (%)", "0", ValueKind::Number, 0, 100},
    Option{"bluetooth", "host_name", "Bluetooth-Adaptername", "", ValueKind::HostName},
    Option{"bluetooth", "host_address", "Bluetooth-Adresse", "", ValueKind::HostAddress},
};

using Values = std::array<std::string, Options.size()>;
enum class ConfigState { Missing, Readable, Unreadable };

struct Config {
    ConfigState state = ConfigState::Unreadable;
    std::string content;
    Values values;
};

enum class SaveResult { Saved, Unchanged, Invalid, Conflict, IoError, RestoreNeeded };

bool validValue(const Option& option, std::string_view value);
Config readConfig(const char* path);
SaveResult writeConfig(const char* path, const Config& original, const Values& values);

} // namespace mission_control
