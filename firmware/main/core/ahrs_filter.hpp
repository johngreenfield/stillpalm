#pragma once

#include "stillpalm_types.hpp"

namespace stillpalm {

// 6-DOF Mahony AHRS filter tuned for 100 Hz IMU updates with:
// - Immediate gravity-aligned initialization on first valid accel sample
// - Dynamic linear-acceleration gating (attenuates Kp to 0 when ||a|-1g| > 0.12g)
// - Stationary-gated integral gyro bias correction (Ki)
class AhrsFilter {
public:
    struct Config {
        float kp = 1.0f;                 // Proportional accel feedback gain (rad/s)
        float ki = 0.04f;                // Integral gyro bias gain (rad/s^2)
        float accel_gate_start = 0.02f;  // Linear accel deviation (g) where Kp begins attenuating
        float accel_gate_end = 0.12f;    // Linear accel deviation (g) where Kp reaches 0
        float stationary_accel_dev = 0.04f;
        float stationary_gyro_dps = 3.5f;
        float max_integral_rad_s = 0.15f;
    };

    AhrsFilter() = default;
    explicit AhrsFilter(const Config& cfg) : cfg_(cfg) {}

    void reset();

    // Update filter with body-frame accelerometer (g) and gyroscope (deg/s).
    void update(const Vec3& accel_g, const Vec3& gyro_dps, float dt_sec);

    bool is_initialized() const { return initialized_; }
    bool is_stationary() const { return stationary_; }

    // Body-to-world orientation quaternion (world +Z is UP).
    const Quat& quaternion() const { return q_; }

    // Estimated world-up (+Z) unit vector expressed in the body frame.
    Vec3 gravity_body() const;

    // Last computed accelerometer trust weight in [0, 1] (for diagnostics/tests).
    float last_accel_weight() const { return last_accel_weight_; }

private:
    Config cfg_{};
    Quat q_{1.0f, 0.0f, 0.0f, 0.0f};
    Vec3 integral_fb_{0.0f, 0.0f, 0.0f};
    bool initialized_ = false;
    bool stationary_ = false;
    float last_accel_weight_ = 1.0f;
};

}  // namespace stillpalm
