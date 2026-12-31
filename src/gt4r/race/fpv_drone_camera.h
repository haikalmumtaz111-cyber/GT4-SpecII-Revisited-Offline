#pragma once

// Universal real-time FPV Cinema Drone camera for GT4 D-Spec 7 replays.
//
// Calibrated to the verified v3.0 Sepang FPV Drone recipe (referensisepang.mp4):
//   - Outside-of-corner centrifugal drift: right turn -> camera swings to car's LEFT,
//     left turn -> camera swings to car's RIGHT, framing car flank + apex kerb + rivals.
//   - Comfortable cinema distance: 7.6 m (braking/apex swoop) <-> 14.5 m (exit/straight pull-back).
//   - Subtle, tasteful horizon banking roll: capped at +-11.5 deg (+-12.5 deg LowRolling).
//   - Organic altitude breathing (0.92..2.75 m) with live road height_at() ground clearance
//     and optional 3D occluder raycast pull-in for tunnels & narrow street circuits.
//   - 3 real-time modes toggled in Replay TV view (R1 cycles, L1 returns to Track TV):
//       Cinema     : faithful referensisepang.mp4 front-leading cinema drone
//       LowRolling : low Russian-Arm height + 48 deg rolling side-front sweeps on straights
//       Orbit360   : Cinema FPV in corners + automatic 8.0 m 360-deg orbit on long straights

#include "gt4r/race/drive_camera.h"
#include "gt4r/race/simulation.h"

#include <functional>
#include <optional>

namespace gt4r::race {

enum class FpvDroneMode : int {
    Off = 0,
    Cinema = 1,
    LowRolling = 2,
    Orbit360 = 3,
};

class FpvDroneCamera {
public:
    // Optional world queries for universal track safety (hills, tunnels, narrow walls):
    //   ground(x, z, from_y) -> road/terrain Y under (x, z), if found.
    //   blocked(a, b)        -> true if scenery occluder hits segment a -> b.
    struct World {
        std::function<std::optional<float>(float x, float z, float from_y)> ground;
        std::function<bool(const gt3r::render::Vec3& a, const gt3r::render::Vec3& b)> blocked;
    };

    void reset();
    void set_zoom(float zoom) { zoom_ = zoom; }

    // Advance one simulation step and produce a ViewPose whose `fov` is in GT4's program angle
    // (radians), matching ReplayCamera::pose so `shown_angle()` and `lens_near()` apply identically.
    bool step(FpvDroneMode mode, const CarState& car, const gt3r::render::Mat4& body, float dt,
              const World& world, ViewPose& out);

private:
    bool initialized_ = false;
    FpvDroneMode last_mode_ = FpvDroneMode::Off;

    // Gimbal-smoothed car tracking state
    float heading_ = 0.0f;
    float heading_vel_ = 0.0f;
    float prev_car_heading_ = 0.0f;
    float turn_curv_ = 0.0f; // smoothed signed curvature (rad/m): <0 right turn, >0 left turn
    float tightness_ = 0.0f; // smoothed corner intensity [0..1]
    float prev_tightness_ = 0.0f;
    float brake_env_ = 0.0f;
    float accel_env_ = 0.0f;
    float time_ = 0.0f;
    float travel_ = 0.0f; // cumulative distance travelled (m) for spatial waves

    // Smooth camera spherical/local state (all filtered to eliminate jumps)
    float dist_ = 10.0f;
    float az_deg_ = -26.0f; // azimuth off car nose (+ right, - left)
    float height_ = 1.45f;
    float roll_deg_ = 0.0f;
    float fov_deg_ = 42.0f;
    float offset_x_ = 0.12f;
    float offset_y_ = 0.04f;
    float occ_pull_ = 0.0f; // 0 open track .. 1 pulled inward for narrow tunnels/walls

    // Speed-invariant car-relative eye offset (zero velocity lag even at 400+ km/h!)
    gt3r::render::Vec3 eye_rel_smooth_{0, 0, 0};
    float ground_lift_ = 0.0f;

    // Automatic 360-degree straightaway orbit state (Orbit360 mode)
    float straight_timer_ = 0.0f;
    float orbit_cooldown_ = 2.0f;
    bool orbiting_ = false;
    float orbit_u_ = 0.0f; // 0..1 progress through 360-degree orbit
    float orbit_dir_ = 1.0f;

    float zoom_ = 1.0f;
};

} // namespace gt4r::race
