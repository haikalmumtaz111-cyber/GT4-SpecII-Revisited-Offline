#include "gt4r/race/fpv_drone_camera.h"

#include "gt4r/race/replay_script.h"

#include <algorithm>
#include <cmath>

namespace gt4r::race {

namespace {

namespace render = gt3r::render;
using RVec = render::Vec3;
constexpr float kPi = 3.14159265f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;

float wrap_pi(float a) {
    a = std::fmod(a + kPi, 2.0f * kPi);
    if (a < 0.0f) a += 2.0f * kPi;
    return a - kPi;
}

float exp_alpha(float rate, float dt) {
    return 1.0f - std::exp(-std::max(rate, 0.0f) * std::clamp(dt, 0.001f, 0.1f));
}

RVec turn_axis(const RVec& v, const RVec& k, float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    return v * c + render::cross(k, v) * s + k * (render::dot(k, v) * (1.0f - c));
}

float horizontal_car_heading(const CarState& car) {
    RVec f{car.forward.x, 0.0f, car.forward.z};
    const float fl = render::length(f);
    if (fl > 1e-4f) f = f * (1.0f / fl);
    else f = {0.0f, 0.0f, 1.0f};

    // Blend slightly toward actual horizontal travel vector at speed so drifts/overtakes look fluid.
    const RVec v{car.velocity.x, 0.0f, car.velocity.z};
    const float vl = render::length(v);
    if (vl > 6.0f && car.speed > 4.0f) {
        const float w = std::clamp((vl - 6.0f) / 14.0f, 0.0f, 0.35f);
        RVec blend = f * (1.0f - w) + (v * (1.0f / vl)) * w;
        const float bl = render::length(blend);
        if (bl > 1e-4f) f = blend * (1.0f / bl);
    }
    return std::atan2(f.x, f.z);
}

} // namespace

void FpvDroneCamera::reset() {
    initialized_ = false;
    heading_vel_ = 0.0f;
    turn_curv_ = 0.0f;
    tightness_ = 0.0f;
    prev_tightness_ = 0.0f;
    brake_env_ = 0.0f;
    accel_env_ = 0.0f;
    occ_pull_ = 0.0f;
    straight_timer_ = 0.0f;
    orbit_cooldown_ = 2.0f;
    orbiting_ = false;
    orbit_u_ = 0.0f;
}

bool FpvDroneCamera::step(FpvDroneMode mode, const CarState& car, const render::Mat4& body, float dt,
                          const World& world, ViewPose& out) {
    if (mode == FpvDroneMode::Off) return false;
    dt = std::clamp(dt, 1.0f / 240.0f, 0.05f);

    const RVec origin{body.at(0, 3), body.at(1, 3), body.at(2, 3)};
    const float car_hdg = horizontal_car_heading(car);
    const float abs_speed = std::max(0.0f, std::hypot(car.velocity.x, car.velocity.z));

    if (!initialized_) {
        initialized_ = true;
        last_mode_ = mode;
        heading_ = prev_car_heading_ = car_hdg;
        heading_vel_ = 0.0f;
        turn_curv_ = 0.0f;
        tightness_ = prev_tightness_ = 0.0f;
        brake_env_ = accel_env_ = 0.0f;
        time_ = 0.0f;
        travel_ = 0.0f;
        dist_ = 9.6f;
        az_deg_ = -26.0f;
        height_ = 1.45f;
        roll_deg_ = -2.5f;
        fov_deg_ = 42.0f;
        offset_x_ = 0.12f;
        offset_y_ = 0.04f;
        occ_pull_ = 0.0f;
        straight_timer_ = 0.0f;
        orbit_cooldown_ = 2.5f;
        orbiting_ = false;
        orbit_u_ = 0.0f;

        const RVec fwd0{std::sin(heading_), 0.0f, std::cos(heading_)};
        const RVec right0 = render::cross(fwd0, {0.0f, 1.0f, 0.0f});
        const float az0 = az_deg_ * kDegToRad;
        eye_rel_smooth_ = right0 * (dist_ * std::sin(az0)) + fwd0 * (dist_ * std::cos(az0)) + RVec{0.0f, height_, 0.0f};
        ground_lift_ = 0.0f;
    }

    if (mode != last_mode_) {
        last_mode_ = mode;
        orbiting_ = false;
        orbit_u_ = 0.0f;
        straight_timer_ = 0.0f;
        orbit_cooldown_ = 1.5f;
    }

    time_ += dt;
    travel_ += abs_speed * dt;

    // 1) Real-time signed turn curvature (rad/m):
    //    In GT4's right-handed Y-up basis (`heading = atan2(x, z)`, `right = cross(fwd, up)`):
    //      d_heading < 0 => turning RIGHT -> turn_curv_ < 0
    //      d_heading > 0 => turning LEFT  -> turn_curv_ > 0
    //    Exact same sign convention as rep4_fpv_drone.py v3.0!
    const float yaw_rate = wrap_pi(car_hdg - prev_car_heading_) / dt;
    prev_car_heading_ = car_hdg;
    const float raw_curv = std::clamp(yaw_rate / std::max(abs_speed, 14.0f), -0.045f, 0.045f);
    turn_curv_ += (raw_curv - turn_curv_) * exp_alpha(3.6f, dt);

    // Gimbal-smoothed level heading (critically damped spring — zero kerb jitter!)
    const float hdg_err = wrap_pi(car_hdg - heading_);
    const float hdg_acc = 42.0f * hdg_err - 13.0f * heading_vel_;
    heading_vel_ = std::clamp(heading_vel_ + hdg_acc * dt, -4.5f, 4.5f);
    heading_ = wrap_pi(heading_ + heading_vel_ * dt);

    // Corner intensity [0..1], braking envelope, and exit-acceleration envelope
    const float raw_tight = std::clamp(std::fabs(turn_curv_) / 0.015f, 0.0f, 1.0f);
    prev_tightness_ = tightness_;
    tightness_ += (raw_tight - tightness_) * exp_alpha(2.8f, dt);
    const float dtight = (tightness_ - prev_tightness_) / dt;

    const float raw_brake = std::clamp(car.brake * 1.15f + std::max(0.0f, dtight * 0.9f), 0.0f, 1.0f);
    brake_env_ += (raw_brake - brake_env_) * exp_alpha(3.5f, dt);

    const float raw_accel = std::clamp(car.throttle * (1.0f - 0.55f * tightness_) * std::clamp(abs_speed / 35.0f, 0.0f, 1.0f) +
                                           std::max(0.0f, -dtight * 1.2f),
                                       0.0f, 1.0f);
    accel_env_ += (raw_accel - accel_env_) * exp_alpha(1.8f, dt);

    const float straight_mask = std::clamp(1.0f - tightness_ * 2.2f, 0.0f, 1.0f);

    // 2) Automatic 360-degree straightaway orbit state machine (Orbit360 mode)
    if (orbit_cooldown_ > 0.0f) orbit_cooldown_ = std::max(0.0f, orbit_cooldown_ - dt);
    if (mode == FpvDroneMode::Orbit360) {
        if (!orbiting_) {
            if (straight_mask > 0.72f && abs_speed > 30.0f && orbit_cooldown_ <= 0.0f) {
                straight_timer_ += dt;
                if (straight_timer_ >= 1.35f) {
                    orbiting_ = true;
                    orbit_u_ = 0.0f;
                    orbit_dir_ = (az_deg_ >= 0.0f) ? 1.0f : -1.0f;
                    straight_timer_ = 0.0f;
                }
            } else {
                straight_timer_ = std::max(0.0f, straight_timer_ - dt * 1.5f);
            }
        } else {
            // Complete a smooth 360-degree orbit in ~5.2 s (accelerates slightly if a corner approaches)
            const float orb_speed = (tightness_ > 0.45f) ? (1.0f / 3.4f) : (1.0f / 5.2f);
            orbit_u_ += dt * orb_speed;
            if (orbit_u_ >= 1.0f) {
                orbiting_ = false;
                orbit_u_ = 0.0f;
                orbit_cooldown_ = 6.5f;
            }
        }
    } else {
        orbiting_ = false;
        orbit_u_ = 0.0f;
        straight_timer_ = 0.0f;
    }

    float orbit_mask = 0.0f;
    float orbit_theta_deg = 0.0f;
    if (orbiting_) {
        const float u = std::clamp(orbit_u_, 0.0f, 1.0f);
        const float s_u = 0.5f - 0.5f * std::cos(kPi * u);
        orbit_theta_deg = orbit_dir_ * 360.0f * s_u;
        orbit_mask = std::pow(std::sin(kPi * u), 1.3f);
    }

    // 3) Spatial + temporal organic breathing phases (synced to distance travelled so speed feels natural)
    const float ph_slow = travel_ * (2.0f * kPi / 820.0f) + time_ * 0.14f;
    const float ph_med = travel_ * (2.0f * kPi / 520.0f) + time_ * 0.22f;
    const float ph_cross = travel_ * (2.0f * kPi / 960.0f) + time_ * 0.18f;

    // 4) Target distance, outside-of-corner azimuth, height, roll, and calibrated FOV (v3.0 recipe!)
    const bool low_mode = (mode == FpvDroneMode::LowRolling);

    // Distance ahead: comfortable 7.6..14.5 m (zero cramped close-ups!)
    const float rolling_phase = std::sin(ph_med + 0.4f);
    const float in_side_shot = low_mode ? std::clamp(straight_mask * (0.5f - 0.5f * rolling_phase) * 1.35f, 0.0f, 1.0f) : 0.0f;

    float dist_target = (low_mode ? 9.8f : 10.4f) - 2.2f * tightness_ - 1.2f * brake_env_ + 3.1f * accel_env_ +
                        2.1f * straight_mask * (0.45f + 0.55f * std::sin(ph_slow)) + 0.9f * std::cos(ph_med);
    if (low_mode) dist_target = dist_target * (1.0f - in_side_shot) + 8.1f * in_side_shot;
    dist_target = std::clamp(dist_target, 7.6f, 14.5f);
    if (orbit_mask > 0.0f) dist_target = dist_target * (1.0f - orbit_mask) + 8.2f * orbit_mask;

    const float pull_factor = std::clamp((dist_target - 7.6f) / 6.9f, 0.0f, 1.0f);

    // OUTSIDE-OF-CORNER Azimuth (verified against all 7 user screenshots of referensisepang.mp4!):
    //   Right turn (turn_curv_ < 0) -> az_target < 0 -> camera on CAR'S LEFT (OUTSIDE!)
    //   Left turn  (turn_curv_ > 0) -> az_target > 0 -> camera on CAR'S RIGHT (OUTSIDE!)
    const float base_mag = low_mode ? ((38.0f - 14.0f * pull_factor) * (1.0f - in_side_shot) + 49.0f * in_side_shot)
                                    : (36.0f - 14.0f * pull_factor);
    const float outside_sign = std::tanh(turn_curv_ * 185.0f);
    const float cross_sign = std::tanh(2.3f * std::sin(ph_cross));
    const float corner_w = std::clamp(tightness_ * 1.65f, 0.0f, 1.0f);
    const float az_sign = std::clamp(corner_w * outside_sign + (1.0f - corner_w) * cross_sign, -1.0f, 1.0f);

    const float max_lat = (low_mode ? 5.9f : 5.5f) * (1.0f - 0.68f * occ_pull_);
    const float max_az_deg = std::asin(std::clamp(max_lat / std::max(dist_target, max_lat + 0.1f), 0.0f, 0.90f)) * kRadToDeg;
    float az_front_deg = std::clamp(az_sign * base_mag, -max_az_deg, max_az_deg);

    // Altitude breathing: 0.95..2.75 m (Cinema) / 0.92..2.00 m (LowRolling)
    float height_target = low_mode ? (0.96f + 0.80f * pull_factor + 0.30f * std::sin(ph_med + 0.6f) - 0.06f * in_side_shot)
                                   : (1.22f + 1.08f * pull_factor + 0.48f * std::sin(ph_med + 0.3f) - 0.22f * accel_env_);
    height_target = std::clamp(height_target, low_mode ? 0.92f : 0.95f, low_mode ? 2.05f : 2.75f);
    if (orbit_mask > 0.0f) {
        const float h_orb = 1.55f + 0.35f * std::sin(orbit_theta_deg * kDegToRad);
        height_target = height_target * (1.0f - orbit_mask) + h_orb * orbit_mask;
    }
    if (occ_pull_ > 0.05f) height_target = std::min(height_target, 1.75f);

    // Subtle, tasteful horizon banking roll (STRICTLY capped <= 11.2..12.2 deg!)
    const float roll_cap = low_mode ? 12.2f : 11.2f;
    const float roll_corner = std::tanh(turn_curv_ * 115.0f) * (low_mode ? 11.2f : 10.2f);
    const float roll_sweep = std::clamp(-std::cos(ph_cross) * 3.0f, -3.2f, 3.2f) * (1.0f - 0.65f * corner_w);
    float roll_target = std::clamp(roll_corner + roll_sweep, -roll_cap, roll_cap);
    if (orbit_mask > 0.0f) {
        const float r_orb = 7.2f * std::sin(orbit_theta_deg * kDegToRad);
        roll_target = roll_target * (1.0f - orbit_mask) + r_orb * orbit_mask;
    }

    // Calibrated GT4 program-angle FOV (becomes ~68-78 deg real 16:9 H-FOV via shown_angle!)
    float fov_target = low_mode ? (44.8f - 6.2f * pull_factor + 0.9f * in_side_shot) : (43.6f - 6.4f * pull_factor);
    if (orbit_mask > 0.0f) fov_target = fov_target * (1.0f - orbit_mask) + 44.0f * orbit_mask;
    fov_target = std::clamp(fov_target, 36.5f, 46.0f);

    // Filter state smoothly (eliminates any twitching or sudden step)
    dist_ += (dist_target - dist_) * exp_alpha(2.4f, dt);
    az_deg_ += (az_front_deg - az_deg_) * exp_alpha(2.3f, dt);
    height_ += (height_target - height_) * exp_alpha(2.2f, dt);
    roll_deg_ += (roll_target - roll_deg_) * exp_alpha(3.2f, dt);
    fov_deg_ += (fov_target - fov_deg_) * exp_alpha(2.6f, dt);

    // Compute speed-invariant car-relative drone offset around the gimbal-level heading frame
    const RVec fwd_h{std::sin(heading_), 0.0f, std::cos(heading_)};
    const RVec right_h = render::cross(fwd_h, {0.0f, 1.0f, 0.0f});
    const float az_eff = (az_deg_ * (1.0f - orbit_mask) + orbit_theta_deg * orbit_mask) * kDegToRad;
    const float local_ex = dist_ * std::sin(az_eff);
    const float local_ahead = dist_ * std::cos(az_eff); // >0 in front of car, <0 behind during 360 orbit

    RVec rel_want = right_h * local_ex + fwd_h * local_ahead + RVec{0.0f, height_, 0.0f};

    // Smooth car-relative offset (zero steady-state bumper lag even at 400+ km/h!)
    eye_rel_smooth_ = eye_rel_smooth_ + (rel_want - eye_rel_smooth_) * exp_alpha(9.0f, dt);
    RVec eye = origin + eye_rel_smooth_;

    // 5) Universal track ground clearance (prevents underground clipping on hilly tracks like Spa/Nordschleife!)
    float lift_want = 0.0f;
    if (world.ground) {
        if (const std::optional<float> gy = world.ground(eye.x, eye.z, eye.y + 4.0f)) {
            lift_want = std::max(0.0f, (*gy + 0.85f) - eye.y);
        }
    }
    ground_lift_ += (lift_want - ground_lift_) * exp_alpha(lift_want > ground_lift_ ? 14.0f : 4.0f, dt);
    eye.y += std::max(ground_lift_, lift_want); // instant floor clamp upward, smooth release downward!

    // 6) Universal 3D scenery occlusion pull-in (gracefully tucks inside narrow street walls & tunnels!)
    const RVec target = origin + RVec{0.0f, 0.55f, 0.0f};
    if (world.blocked) {
        const bool hit = world.blocked(eye, target);
        const float want_pull = hit ? 1.0f : 0.0f;
        occ_pull_ += (want_pull - occ_pull_) * exp_alpha(hit ? 9.0f : 1.5f, dt);
        if (hit) {
            const float safe_ex = local_ex * 0.25f;
            const float safe_ahead = std::copysign(std::min(std::fabs(local_ahead), 7.6f), local_ahead);
            RVec fallback = origin + right_h * safe_ex + fwd_h * safe_ahead + RVec{0.0f, std::min(height_, 1.65f), 0.0f};
            if (world.ground) {
                if (const std::optional<float> gy = world.ground(fallback.x, fallback.z, fallback.y + 4.0f))
                    fallback.y = std::max(fallback.y, *gy + 0.85f);
            }
            if (!world.blocked(fallback, target)) eye = fallback;
        }
    }

    // Rule-of-thirds horizontal & vertical framing offset (proportional to lateral offset)
    const float ox_target = std::clamp(-local_ex * 0.040f * (1.0f - orbit_mask), -0.22f, 0.22f);
    const float oy_target = std::clamp(0.05f - 0.035f * (height_ - 1.2f) / 1.5f, -0.03f, 0.08f);
    offset_x_ += (ox_target - offset_x_) * exp_alpha(3.0f, dt);
    offset_y_ += (oy_target - offset_y_) * exp_alpha(3.0f, dt);

    // 7) Assemble camera basis identically to ReplayCamera::pose (with held-Triangle zoom & roll)
    const RVec to = target - eye;
    const float dist = render::length(to);
    if (!(dist > 1e-3f)) return false;

    const float zoom = std::clamp(zoom_, 1.0f, 3.0f);
    const float shown_deg = std::clamp(fov_deg_ / zoom, 10.0f, 52.0f);

    RVec dir = to * (1.0f / dist);
    float pitch = -std::atan2(dir.y, std::sqrt(dir.x * dir.x + dir.z * dir.z)) * kRadToDeg;
    float yaw = 180.0f - std::atan2(dir.x, dir.z) * kRadToDeg;

    // Apply GT4's signature 0.15*f lower framing + subtle rule-of-thirds offset
    yaw -= offset_x_ * shown_deg * 0.5f;
    pitch -= 0.15f * shown_deg * std::cos(pitch * kDegToRad);
    pitch += offset_y_ * shown_deg * 0.5f;

    const float ya = (180.0f - yaw) * kDegToRad;
    const float pa = pitch * kDegToRad;
    RVec ahead{std::sin(ya) * std::cos(pa), -std::sin(pa), std::cos(ya) * std::cos(pa)};
    RVec right = render::cross(ahead, {0.0f, 1.0f, 0.0f});
    if (render::length(right) < 1e-4f) right = {1.0f, 0.0f, 0.0f};
    right = render::normalize(right);
    RVec upv = render::cross(right, ahead);

    if (roll_deg_ != 0.0f) {
        const float a = roll_deg_ * kDegToRad;
        right = turn_axis(right, ahead, a);
        upv = turn_axis(upv, ahead, a);
    }

    out.eye = eye;
    out.view.m = {right.x, upv.x, -ahead.x, 0.0f,
                  right.y, upv.y, -ahead.y, 0.0f,
                  right.z, upv.z, -ahead.z, 0.0f,
                  -render::dot(right, eye), -render::dot(upv, eye), render::dot(ahead, eye), 1.0f};
    out.fov = shown_deg * kDegToRad;
    out.body_hidden = false;
    out.on_board = false;
    out.heard_in_car = false;
    out.haze = false;
    out.depth_of_field = false;
    out.f_number = 8.0f;
    out.focus = std::max(dist + 0.7f, least_focus(shown_deg));
    return true;
}

} // namespace gt4r::race
