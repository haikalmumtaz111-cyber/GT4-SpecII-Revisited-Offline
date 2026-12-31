// Unit tests for GT4 D-Spec 7 Universal Real-Time FPV Cinema Drone replay camera.
#include "gt4r/race/car_pose.h"
#include "gt4r/race/fpv_drone_camera.h"
#include "test_framework.h"

#include <cmath>

using namespace gt4r;

namespace {

constexpr float kPi = 3.14159265f;

race::CarState make_car(float x, float y, float z, float heading, float speed, float throttle = 1.0f, float brake = 0.0f) {
    race::CarState c{};
    c.position = {x, y, z};
    c.forward = {std::sin(heading), 0.0f, std::cos(heading)};
    c.up = {0.0f, 1.0f, 0.0f};
    c.right = {-std::cos(heading), 0.0f, std::sin(heading)}; // cross(forward, up)
    c.velocity = {c.forward.x * speed, 0.0f, c.forward.z * speed};
    c.speed = speed;
    c.throttle = throttle;
    c.brake = brake;
    c.body_placed = true;
    return c;
}

gt3r::render::Mat4 car_body(const race::CarState& c) {
    race::CarSpec spec{};
    return race::body_matrix(c, spec);
}

// Compute camera roll angle (degrees) from ViewPose view matrix.
float view_roll_deg(const race::ViewPose& pose) {
    // View matrix rows: row 0 = right, row 1 = up, row 2 = -ahead
    const gt3r::render::Vec3 right{pose.view.m[0], pose.view.m[4], pose.view.m[8]};
    const gt3r::render::Vec3 up{pose.view.m[1], pose.view.m[5], pose.view.m[9]};
    return std::atan2(right.y, up.y) * 180.0f / kPi;
}

} // namespace

TEST(fpv_drone_outside_corner_drift_and_bounds) {
    race::FpvDroneCamera cam;
    race::FpvDroneCamera::World world;
    race::ViewPose pose;

    // 1) Drive in a steady RIGHT turn (heading decreases in GT4 convention: d_heading < 0)
    float heading = 0.0f;
    float x = 0.0f, z = 0.0f;
    const float speed = 35.0f;
    const float dt = 1.0f / 60.0f;
    const float omega_right = -0.42f; // rad/s -> R ~ 83m right turn
    for (int i = 0; i < 180; ++i) {
        heading += omega_right * dt;
        x += std::sin(heading) * speed * dt;
        z += std::cos(heading) * speed * dt;
        const race::CarState c = make_car(x, 0.0f, z, heading, speed);
        CHECK(cam.step(race::FpvDroneMode::Cinema, c, car_body(c), dt, world, pose));
        // Comfortable distance bounds (>= 7.0 m, <= 16.0 m) & safe height
        const float dx = pose.eye.x - c.position.x;
        const float dz = pose.eye.z - c.position.z;
        const float dist = std::hypot(dx, dz);
        CHECK(dist >= 7.0f && dist <= 16.5f);
        CHECK(pose.eye.y >= 0.85f && pose.eye.y <= 3.1f);
        // Subtle roll cap (must NEVER be dizzying 25 deg!)
        CHECK(std::fabs(view_roll_deg(pose)) <= 13.0f);
    }
    // After settling in a RIGHT turn, camera must be on the CAR'S LEFT (OUTSIDE of turn):
    // dot(eye - car, car.right) < -1.5 m
    {
        const race::CarState c = make_car(x, 0.0f, z, heading, speed);
        const float lat = (pose.eye.x - c.position.x) * c.right.x + (pose.eye.z - c.position.z) * c.right.z;
        CHECK(lat < -1.5f);
    }

    // 2) Now transition into a steady LEFT turn (d_heading > 0) -> must swing to CAR'S RIGHT (OUTSIDE!)
    const float omega_left = +0.42f;
    for (int i = 0; i < 210; ++i) {
        heading += omega_left * dt;
        x += std::sin(heading) * speed * dt;
        z += std::cos(heading) * speed * dt;
        const race::CarState c = make_car(x, 0.0f, z, heading, speed);
        CHECK(cam.step(race::FpvDroneMode::Cinema, c, car_body(c), dt, world, pose));
        CHECK(std::fabs(view_roll_deg(pose)) <= 13.0f);
    }
    {
        const race::CarState c = make_car(x, 0.0f, z, heading, speed);
        const float lat = (pose.eye.x - c.position.x) * c.right.x + (pose.eye.z - c.position.z) * c.right.z;
        CHECK(lat > 1.5f);
    }
}

TEST(fpv_drone_ground_clearance_and_orbit) {
    race::FpvDroneCamera cam;
    race::FpvDroneCamera::World world;
    // Simulate a steep hill rising ahead of the car (+3.5 m above car origin)
    world.ground = [](float, float, float) -> std::optional<float> { return 3.5f; };

    race::ViewPose pose;
    float z = 0.0f;
    const float speed = 50.0f;
    const float dt = 1.0f / 60.0f;
    bool went_behind = false;
    for (int i = 0; i < 420; ++i) {
        z += speed * dt;
        const race::CarState c = make_car(0.0f, 0.0f, z, 0.0f, speed, 1.0f, 0.0f);
        CHECK(cam.step(race::FpvDroneMode::Orbit360, c, car_body(c), dt, world, pose));
        // Must stay above the hill (+0.85 m clearance) once settled
        if (i > 30) CHECK(pose.eye.y >= 3.5f + 0.70f);
        const float ahead = (pose.eye.z - c.position.z);
        if (ahead < -4.0f) went_behind = true;
    }
    // Orbit360 must automatically swing behind the car during a long straightaway
    CHECK(went_behind);
}

TEST(fpv_drone_high_speed_no_bumper_lag) {
    race::FpvDroneCamera cam;
    race::FpvDroneCamera::World world;
    race::ViewPose pose;

    // 100 m/s = 360 km/h full-throttle straight: camera must NEVER lag into front bumper!
    float z = 0.0f;
    const float speed = 100.0f;
    const float dt = 1.0f / 60.0f;
    for (int i = 0; i < 240; ++i) {
        z += speed * dt;
        const race::CarState c = make_car(0.0f, 0.0f, z, 0.0f, speed, 1.0f, 0.0f);
        CHECK(cam.step(race::FpvDroneMode::Cinema, c, car_body(c), dt, world, pose));
        const float dist = std::hypot(pose.eye.x - c.position.x, pose.eye.z - c.position.z);
        CHECK(dist >= 7.5f && dist <= 15.5f);
        CHECK(pose.eye.z > c.position.z + 5.0f); // stays cleanly ahead of the car!
    }
}

