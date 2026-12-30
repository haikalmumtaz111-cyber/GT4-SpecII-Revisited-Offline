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
#include <span>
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

// Tracks real-time 3-sector timing (S1 / S2 / S3) for every car in a race using track splits
// (or 1/3 & 2/3 of lap length if the course defines fewer than 2 splits).
// Sector states: 0 = none/running, 1 = yellow (slower), 2 = green (personal best), 3 = purple (overall best).
struct SectorTracker {
    struct Car {
        int last_counter = 0;
        int sector = 0;         // 0=S1, 1=S2, 2=S3
        float prev_v = 0;
        bool has_v = false;
        s64 sector_start_ms = -1;
        s64 hold_until_ms = -1; // keep completed lap's S1/S2/S3 visible briefly into next lap
        std::array<s64, 3> cur_ms{-1, -1, -1};
        std::array<u8, 3> cur_state{0, 0, 0};
        std::array<s64, 3> best_ms{-1, -1, -1};
    };

    std::vector<Car> cars;
    std::array<s64, 3> overall_best{-1, -1, -1};
    s64 last_time_ms = -1;

    void reset() {
        cars.clear();
        overall_best = {-1, -1, -1};
        last_time_ms = -1;
    }

    void record(size_t i, int s, s64 dur_ms) {
        if (s < 0 || s >= 3 || dur_ms < 1000 || dur_ms > 3600000) return;
        Car& c = cars[i];
        u8 st = 1; // yellow
        if (overall_best[size_t(s)] < 0 || dur_ms <= overall_best[size_t(s)]) {
            overall_best[size_t(s)] = dur_ms;
            if (c.best_ms[size_t(s)] < 0 || dur_ms < c.best_ms[size_t(s)]) c.best_ms[size_t(s)] = dur_ms;
            st = 3; // purple (overall fastest)
        } else if (c.best_ms[size_t(s)] < 0 || dur_ms <= c.best_ms[size_t(s)]) {
            c.best_ms[size_t(s)] = dur_ms;
            st = 2; // green (personal best)
        }
        c.cur_ms[size_t(s)] = dur_ms;
        c.cur_state[size_t(s)] = st;
    }

    void update(s64 now_ms, double lap_len, std::span<const float> splits,
                std::span<const int> counters, std::span<const s64> base_ms,
                std::span<const s64> line_ms, std::span<const float> course_v) {
        if (lap_len < 100.0 || counters.empty()) return;
        if (last_time_ms >= 0 && now_ms < last_time_ms) reset();
        last_time_ms = now_ms;
        const size_t n = counters.size();
        if (cars.size() != n) {
            reset();
            cars.resize(n);
            last_time_ms = now_ms;
        }
        float b1 = float(lap_len / 3.0), b2 = float(2.0 * lap_len / 3.0);
        if (splits.size() >= 2) {
            const float s0 = splits.front(), s1 = splits.back();
            if (s0 > 20.0f && s1 > s0 + 20.0f && s1 < float(lap_len) - 20.0f) b1 = s0, b2 = s1;
        }
        for (size_t i = 0; i < n; ++i) {
            Car& c = cars[i];
            const int ctr = counters[i];
            const float v = course_v[i];
            if (!c.has_v) {
                c.has_v = true;
                c.prev_v = v;
                c.last_counter = ctr;
                c.sector = v >= b2 ? 2 : v >= b1 ? 1 : 0;
                c.sector_start_ms = ctr >= 1 && base_ms[i] >= 0 ? base_ms[i] : now_ms;
                continue;
            }
            if (ctr > c.last_counter) {
                const s64 cross = (c.last_counter == 0 && ctr == 1 && base_ms[i] >= 0 && base_ms[i] <= now_ms)
                                      ? base_ms[i]
                                      : (line_ms[i] >= 0 ? line_ms[i] : now_ms);
                if (c.last_counter >= 1 && c.sector == 2 && c.sector_start_ms >= 0) {
                    record(i, 2, cross - c.sector_start_ms);
                    c.hold_until_ms = cross + 4000; // hold S1/S2/S3 for 4s after crossing S/F line
                }
                c.last_counter = ctr;
                c.sector = 0;
                c.sector_start_ms = cross;
                c.prev_v = v;
                continue;
            }
            // Clear prior lap's S2/S3 once the 4s post-line hold expires
            if (c.hold_until_ms >= 0 && now_ms >= c.hold_until_ms && c.sector == 0) {
                c.cur_ms = {-1, -1, -1};
                c.cur_state = {0, 0, 0};
                c.hold_until_ms = -1;
            }
            if (ctr >= 1) {
                // Forward crossing of sector boundary (guard against wrap-around jumps)
                const float dv = v - c.prev_v;
                if (dv >= 0.0f && dv < float(lap_len) * 0.25f) {
                    if (c.sector == 0 && c.prev_v < b1 && v >= b1) {
                        if (c.hold_until_ms >= 0) {
                            c.cur_ms = {-1, -1, -1};
                            c.cur_state = {0, 0, 0};
                            c.hold_until_ms = -1;
                        }
                        if (c.sector_start_ms >= 0) record(i, 0, now_ms - c.sector_start_ms);
                        c.sector = 1;
                        c.sector_start_ms = now_ms;
                    } else if (c.sector == 1 && c.prev_v < b2 && v >= b2) {
                        if (c.sector_start_ms >= 0) record(i, 1, now_ms - c.sector_start_ms);
                        c.sector = 2;
                        c.sector_start_ms = now_ms;
                    }
                }
            }
            c.prev_v = v;
        }
    }
};

} // namespace gt4r::offline_ai
