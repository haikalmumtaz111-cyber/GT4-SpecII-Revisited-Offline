#pragma once

// Offline AI difficulty overrides (GT4 R-Spec Offline fork):
// - [ai] grip_bonus: replaces GT4 Arcade's hardcoded +20% AI tire grip cheat (single_race_class_grip)
//   with a user-chosen percentage (-20% .. +15%, default 0% Fair, or "default" for vanilla +20% GT4).
// - [ai] pace_pct: scales AI throttle, braking, and cornering speeds (75% .. 110%, default 100%).
// Stored in config.ini [ai] and copied into WorldSetup::options / WorldSetup::pace at race start
// so replays stay deterministic and online races / license tests / missions are never altered.

#include "base/config.h"
#include "gt4r/app/page.h"
#include "gt4r/base/types.h"
#include "gt4r/sim/ai/drivers.h"
#include "gt4r/sim/rules_step.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace gt4r::offline_ai {

inline constexpr const char* kSection = "ai";
inline constexpr const char* kGripKey = "grip_bonus";
inline constexpr const char* kPaceKey = "pace_pct";
inline constexpr const char* kGripOption = "offline_ai_grip";

inline bool valid_grip(const std::string& v) {
    return v == "default" || v == "15" || v == "10" || v == "5" ||
           v == "0" || v == "-5" || v == "-10" || v == "-15" || v == "-20";
}

inline bool valid_pace(const std::string& v) {
    return v == "75" || v == "80" || v == "85" || v == "90" || v == "95" ||
           v == "100" || v == "105" || v == "110";
}

inline std::string grip_key(const gt3r::IniDocument& cfg) {
    const std::string v = cfg.get(kSection, kGripKey).value_or("0");
    return valid_grip(v) ? v : std::string("0");
}

inline std::string pace_key(const gt3r::IniDocument& cfg) {
    const std::string v = cfg.get(kSection, kPaceKey).value_or("100");
    return valid_pace(v) ? v : std::string("100");
}

inline int pace_percent(const gt3r::IniDocument& cfg) {
    return std::clamp(std::atoi(pace_key(cfg).c_str()), 75, 110);
}

inline std::vector<std::pair<std::string, std::string>> grip_options() {
    return {
        {"-20", "-20% (Very Easy)"},
        {"-15", "-15% (Easy)"},
        {"-10", "-10% (Relaxed)"},
        {"-5", "-5% (Slightly Easier)"},
        {"0", "0% Fair (No AI Cheat)"},
        {"5", "+5%"},
        {"10", "+10%"},
        {"15", "+15%"},
        {"default", "Default (+20% GT4 Arcade)"},
    };
}

inline std::vector<std::pair<std::string, std::string>> pace_options() {
    return {
        {"75", "75% (Very Slow)"},
        {"80", "80% (Easy)"},
        {"85", "85% (Relaxed)"},
        {"90", "90% (Mild)"},
        {"95", "95% (Close)"},
        {"100", "100% (Normal)"},
        {"105", "105% (Fast)"},
        {"110", "110% (Alien)"},
    };
}

// Adds "AI tire grip" and "AI pace" rows to any PageRows menu (Settings or Quick Race).
inline void add_rows(PageRows& rows, gt3r::IniDocument& cfg, std::function<void()> save) {
    rows.pick("AI tire grip", grip_options(), grip_key(cfg), [&cfg, save](const std::string& v) {
        cfg.set(kSection, kGripKey, v);
        save();
    });
    rows.pick("AI pace", pace_options(), pace_key(cfg), [&cfg, save](const std::string& v) {
        cfg.set(kSection, kPaceKey, v);
        save();
    });
}

// Resolves AI class_grip from WorldSetup::options for offline races.
// If kGripOption is absent (e.g. online races, license tests, missions, or legacy replays) or "default",
// preserves vanilla GT4 behavior.
template <class Options>
inline std::array<gt3r::s8, 4> resolve_class_grip(const Options& options,
                                                  std::array<gt3r::s8, 4> event_grip,
                                                  bool event_grips,
                                                  bool prologue) {
    if (!event_grips) {
        if (const auto it = options.find(kGripOption); it != options.end()) {
            if (const std::string* s = std::get_if<std::string>(&it->second); s && *s != "default" && valid_grip(*s)) {
                const gt3r::s8 pct = gt3r::s8(std::clamp(std::atoi(s->c_str()), -20, 20));
                return {pct, pct, pct, pct};
            }
        }
    }
    return (event_grips || prologue) ? event_grip : sim::rules::single_race_class_grip(event_grip);
}

// Scales AI throttle, braking, and cornering speeds in sim::ai::Pace for offline races.
inline void apply_pace(const gt3r::IniDocument& cfg, sim::ai::Pace& pace) {
    const int pct = pace_percent(cfg);
    if (pct == 100) return;
    const auto scale = [&](u8 base, int hi) -> u8 {
        const int b = base == 0 ? 100 : int(base);
        return u8(std::clamp(int(std::lround(double(b) * double(pct) / 100.0)), 50, hi));
    };
    for (size_t k = 0; k < 4; ++k) {
        pace.throttle[k] = scale(pace.throttle[k], 100);
        pace.brake[k] = scale(pace.brake[k], 125);
        pace.corner[k] = scale(pace.corner[k], 125);
    }
}

} // namespace gt4r::offline_ai
