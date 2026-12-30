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

// Shared manufacturer/team accent color (0xRRGGBB) for F1 26 leaderboard stripes and dynamic minimap dots.
inline u32 team_color_rgb(const std::string& car_name) {
    std::string lo = car_name;
    for (char& ch : lo)
        if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
    if (lo.find("red bull") != std::string::npos || lo.find("verstappen") != std::string::npos || lo.find("rb") != std::string::npos) return 0x3671C6u;
    if (lo.find("mercedes") != std::string::npos || lo.find("amg") != std::string::npos || lo.find("w17") != std::string::npos) return 0x27F4D2u;
    if (lo.find("ferrari") != std::string::npos || lo.find("sf-") != std::string::npos || lo.find("alfa") != std::string::npos) return 0xE8002Du;
    if (lo.find("mclaren") != std::string::npos || lo.find("mp4") != std::string::npos) return 0xFF8000u;
    if (lo.find("aston") != std::string::npos || lo.find("jaguar") != std::string::npos || lo.find("bentley") != std::string::npos) return 0x229971u;
    if (lo.find("renault") != std::string::npos || lo.find("alpine") != std::string::npos) return 0x38BDF8u;
    if (lo.find("bmw") != std::string::npos || lo.find("ford") != std::string::npos || lo.find("williams") != std::string::npos) return 0x1C69D4u;
    if (lo.find("porsche") != std::string::npos || lo.find("ruf") != std::string::npos || lo.find("lotus") != std::string::npos || lo.find("corvette") != std::string::npos) return 0xFACC15u;
    if (lo.find("audi") != std::string::npos || lo.find("toyota") != std::string::npos || lo.find("honda") != std::string::npos || lo.find("nissan") != std::string::npos) return 0xEB2026u;
    if (lo.find("pagani") != std::string::npos || lo.find("subaru") != std::string::npos) return 0x38BDF8u;
    static constexpr u32 kPalette[] = {0x27F4D2u, 0xFF8000u, 0x3671C6u, 0xE8002Du, 0x229971u, 0xFACC15u, 0x38BDF8u, 0xC06BFFu};
    size_t hsh = 0;
    for (unsigned char c : lo) hsh = hsh * 31u + c;
    return kPalette[hsh % std::size(kPalette)];
}

// F1 2026 Visual Telemetry Engine:
// - Automatically detects S MODE straight-line zones from circuit centerline checkpoints (any track!)
// - Computes live countdown meters to next S MODE zone (1..250m) and OVERTAKE distance to car ahead (<250m)
// - Runs a realistic 6-state visual ERS battery simulation (0..100%):
//     0 = DEPLOYING, 1 = HARVESTING, 2 = BOOST ACTIVE, 3 = OVERTAKE MODE, 4 = OVERTAKE BOOST, 5 = BATTERY DEPLETED
struct F1Telemetry {
    struct RibbonPt {
        float x = 0, z = 0, v = 0;
        bool smode = false;
    };

    std::vector<RibbonPt> track;
    float lap_len = 0;
    float batt = 0.85f;
    u8 ers_state = 0;
    bool depleted_latch = false;
    bool s_mode = false;
    float s_mode_dist_m = -1.0f;
    float overtake_dist_m = -1.0f;
    s64 last_ms = -1;

    void reset() {
        batt = 0.85f;
        ers_state = 0;
        depleted_latch = false;
        s_mode = false;
        s_mode_dist_m = -1.0f;
        overtake_dist_m = -1.0f;
        last_ms = -1;
    }

    template <class CheckpointList>
    void init_track(const CheckpointList& checkpoints, float length_m) {
        track.clear();
        lap_len = length_m;
        if (checkpoints.size() < 8 || length_m < 100.0f) return;

        // Sort checkpoint indices by v (distance along lap)
        std::vector<size_t> idx(checkpoints.size());
        for (size_t i = 0; i < idx.size(); ++i) idx[i] = i;
        std::sort(idx.begin(), idx.end(), [&](size_t a, size_t b) { return checkpoints[a].v < checkpoints[b].v; });

        // Downsample to ~16m spacing for crisp GPU ribbon & smooth curvature estimation
        const float step_m = std::clamp(length_m / 360.0f, 12.0f, 22.0f);
        float last_v = -1e9f;
        for (size_t k : idx) {
            const auto& cp = checkpoints[k];
            if (cp.v < 0.0f || cp.v >= length_m) continue;
            if (cp.v - last_v >= step_m || track.empty()) {
                track.push_back({cp.middle.x, cp.middle.z, cp.v, false});
                last_v = cp.v;
            }
        }
        const size_t n = track.size();
        if (n < 12) {
            track.clear();
            return;
        }

        // Compute smoothed curvature (rad/m) around the closed loop
        std::vector<float> curv(n, 0.0f);
        const auto wrap_ang = [](float a) {
            while (a > 3.14159265f) a -= 6.2831853f;
            while (a < -3.14159265f) a += 6.2831853f;
            return a;
        };
        for (size_t i = 0; i < n; ++i) {
            const RibbonPt& p0 = track[(i + n - 1) % n];
            const RibbonPt& p1 = track[i];
            const RibbonPt& p2 = track[(i + 1) % n];
            const float dx1 = p1.x - p0.x, dz1 = p1.z - p0.z;
            const float dx2 = p2.x - p1.x, dz2 = p2.z - p1.z;
            const float ds = 0.5f * (std::hypot(dx1, dz1) + std::hypot(dx2, dz2));
            if (ds > 1.0f) {
                const float dth = std::fabs(wrap_ang(std::atan2(dz2, dx2) - std::atan2(dz1, dx1)));
                curv[i] = dth / ds;
            }
        }
        std::vector<float> smooth(n, 0.0f);
        for (size_t i = 0; i < n; ++i) {
            float sum = 0.0f;
            for (int d = -2; d <= 2; ++d) sum += curv[(i + n + size_t(d)) % n];
            smooth[i] = sum / 5.0f;
        }

        // Mark straight runs (two-pass: prefer >=250m straights, relax to >=150m on street circuits like Monaco)
        auto mark_runs = [&](float max_curv, float min_len_m) -> bool {
            bool any = false;
            std::vector<u8> ok(n, 0);
            for (size_t i = 0; i < n; ++i) ok[i] = smooth[i] < max_curv ? 1 : 0;
            // Find a non-straight start so wrapped runs across S/F are measured whole
            size_t start = 0;
            while (start < n && ok[start]) ++start;
            if (start == n) {
                for (auto& pt : track) pt.smode = true;
                return true;
            }
            size_t i = 0;
            while (i < n) {
                const size_t k = (start + i) % n;
                if (!ok[k]) { ++i; continue; }
                size_t j = i;
                while (j < n && ok[(start + j) % n]) ++j;
                const size_t run_cnt = j - i;
                const float run_len = float(run_cnt) * (length_m / float(n));
                if (run_len >= min_len_m) {
                    // Trim last ~2 points before braking zone end so S MODE closes approaching the corner
                    const size_t end_trim = run_cnt > 4 ? 2 : 0;
                    for (size_t t = i; t < j - end_trim; ++t) track[(start + t) % n].smode = true;
                    any = true;
                }
                i = j;
            }
            return any;
        };
        if (!mark_runs(0.0029f, 250.0f)) mark_runs(0.0044f, 145.0f);
    }

    void update(s64 now_ms, float course_v, float speed_mps, float throttle, float brake, s64 gap_ahead_ms, float dist_ahead_m) {
        if (last_ms >= 0 && now_ms < last_ms) reset();
        const float dt = last_ms >= 0 ? std::clamp(float(now_ms - last_ms) / 1000.0f, 0.0f, 0.1f) : 0.0f;
        last_ms = now_ms;

        const float speed_kmh = std::fabs(speed_mps) * 3.6f;

        // 1. S MODE active & approach countdown (1..250m)
        s_mode = false;
        s_mode_dist_m = -1.0f;
        if (!track.empty() && lap_len >= 100.0f) {
            float v = std::fmod(course_v, lap_len);
            if (v < 0.0f) v += lap_len;
            // Find nearest point at or just before v
            size_t cur = 0;
            float best_d = 1e30f;
            for (size_t i = 0; i < track.size(); ++i) {
                const float d = std::fabs(track[i].v - v);
                if (d < best_d) best_d = d, cur = i;
            }
            if (track[cur].smode && brake < 0.12f && speed_kmh >= 120.0f) {
                s_mode = true;
            } else if (!track[cur].smode) {
                // Scan forward up to 260m for next S MODE zone entry
                const size_t n = track.size();
                for (size_t step = 1; step < n; ++step) {
                    const size_t idx = (cur + step) % n;
                    float dist = track[idx].v - v;
                    if (dist < 0.0f) dist += lap_len;
                    if (dist > 250.0f) break;
                    if (track[idx].smode) {
                        if (dist >= 1.0f) s_mode_dist_m = dist;
                        break;
                    }
                }
            }
        } else if (brake < 0.12f && throttle >= 0.85f && speed_kmh >= 175.0f) {
            s_mode = true;
        }

        // 2. Overtake availability (<1.05s) & countdown distance (10..250m)
        const bool overtake_avail = gap_ahead_ms > 0 && gap_ahead_ms <= 1050;
        overtake_dist_m = -1.0f;
        if (!overtake_avail && gap_ahead_ms > 1050 && gap_ahead_ms <= 4500) {
            float d = dist_ahead_m;
            if (!(d > 0.0f)) d = (float(gap_ahead_ms) / 1000.0f) * std::max(speed_mps, 25.0f);
            if (d >= 8.0f && d <= 250.0f) overtake_dist_m = d;
        }

        // 3. Real-time F1 2026 visual ERS battery simulation (0..100%)
        if (dt > 0.0f) {
            const bool braking = brake > 0.08f && speed_kmh > 15.0f;
            const bool coasting = throttle < 0.12f && speed_kmh > 45.0f;
            if (braking) {
                batt = std::min(1.0f, batt + (0.14f * brake + 0.03f) * dt);
                if (batt >= 0.06f) depleted_latch = false;
                ers_state = 1; // HARVESTING
            } else if (coasting) {
                batt = std::min(1.0f, batt + 0.045f * dt);
                if (batt >= 0.06f) depleted_latch = false;
                ers_state = 1; // HARVESTING
            } else if (depleted_latch || batt <= 0.004f) {
                batt = 0.0f;
                depleted_latch = true;
                ers_state = 5; // BATTERY DEPLETED
            } else if (overtake_avail) {
                if (throttle >= 0.90f && speed_kmh >= 60.0f) {
                    batt = std::max(0.0f, batt - 0.085f * dt);
                    ers_state = 4; // OVERTAKE BOOST (bright cyan glow)
                } else {
                    batt = std::max(0.0f, batt - 0.022f * throttle * dt);
                    ers_state = 3; // OVERTAKE MODE (cyan arc)
                }
            } else if (throttle >= 0.92f && speed_kmh >= 85.0f) {
                batt = std::max(0.0f, batt - 0.062f * dt);
                ers_state = 2; // BOOST ACTIVE (bright yellow glow)
            } else {
                batt = std::max(0.0f, batt - 0.016f * throttle * dt);
                ers_state = 0; // DEPLOYING (normal yellow)
            }
            if (batt <= 0.004f && ers_state != 1) {
                batt = 0.0f;
                depleted_latch = true;
                ers_state = 5;
            }
        }
    }
};

} // namespace gt4r::offline_ai
