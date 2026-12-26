#include "ahrs_filter.hpp"

#include <algorithm>
#include <cmath>

namespace stillpalm {

void AhrsFilter::reset() {
    q_ = {1.0f, 0.0f, 0.0f, 0.0f};
    integral_fb_ = {0.0f, 0.0f, 0.0f};
    initialized_ = false;
    stationary_ = false;
    last_accel_weight_ = 1.0f;
}

Vec3 AhrsFilter::gravity_body() const {
    // Rotate world +Z (0, 0, 1) into body frame via q^-1 * (0,0,1) * q.
    return {
        2.0f * (q_.x * q_.z - q_.w * q_.y),
        2.0f * (q_.w * q_.x + q_.y * q_.z),
        q_.w * q_.w - q_.x * q_.x - q_.y * q_.y + q_.z * q_.z,
    };
}

void AhrsFilter::update(const Vec3& accel_g, const Vec3& gyro_dps, float dt_sec) {
    const float dt = std::clamp(dt_sec, 0.0005f, 0.1f);
    const float accel_mag = accel_g.norm();

    // Immediate gravity-aligned initialization on first valid accel sample.
    if (!initialized_) {
        if (accel_mag > 0.2f) {
            const Vec3 a_hat = accel_g * (1.0f / accel_mag);
            q_ = Quat::from_two_vectors(a_hat, Vec3{0.0f, 0.0f, 1.0f});
            integral_fb_ = {0.0f, 0.0f, 0.0f};
            initialized_ = true;
        } else {
            return;
        }
    }

    Vec3 omega{
        gyro_dps.x * kDegToRad,
        gyro_dps.y * kDegToRad,
        gyro_dps.z * kDegToRad,
    };

    const float accel_dev = std::fabs(accel_mag - 1.0f);
    const float gyro_mag_dps = gyro_dps.norm();
    stationary_ = (accel_dev <= cfg_.stationary_accel_dev) &&
                  (gyro_mag_dps <= cfg_.stationary_gyro_dps);

    // Smoothly attenuate Kp toward 0 as | |accel| - 1g | approaches accel_gate_end (0.12g).
    float w_acc = 0.0f;
    if (accel_mag > 0.2f && accel_dev < cfg_.accel_gate_end) {
        const float span = std::max(cfg_.accel_gate_end - cfg_.accel_gate_start, 1e-4f);
        const float t = std::clamp((accel_dev - cfg_.accel_gate_start) / span, 0.0f, 1.0f);
        const float one_minus_t = 1.0f - t;
        // Cubic falloff strongly suppresses lateral acceleration (e.g. 0.4g lateral -> 0.077g mag dev)
        // while keeping full trust near 1.0g.
        w_acc = one_minus_t * one_minus_t * one_minus_t;
    }
    last_accel_weight_ = w_acc;

    if (w_acc > 0.0f) {
        const Vec3 a_hat = accel_g * (1.0f / accel_mag);
        const Vec3 g_est = gravity_body();
        const Vec3 err = a_hat.cross(g_est);

        if (stationary_ && cfg_.ki > 0.0f) {
            integral_fb_.x = std::clamp(integral_fb_.x + cfg_.ki * err.x * dt,
                                        -cfg_.max_integral_rad_s, cfg_.max_integral_rad_s);
            integral_fb_.y = std::clamp(integral_fb_.y + cfg_.ki * err.y * dt,
                                        -cfg_.max_integral_rad_s, cfg_.max_integral_rad_s);
            integral_fb_.z = std::clamp(integral_fb_.z + cfg_.ki * err.z * dt,
                                        -cfg_.max_integral_rad_s, cfg_.max_integral_rad_s);
        }

        const float kp_eff = cfg_.kp * w_acc;
        omega = omega + (err * kp_eff) + integral_fb_;
    } else {
        omega = omega + integral_fb_;
    }

    // Integrate quaternion derivative: q_dot = 0.5 * q * (0, omega)
    const Quat q_dot{
        0.5f * (-q_.x * omega.x - q_.y * omega.y - q_.z * omega.z),
        0.5f * ( q_.w * omega.x + q_.y * omega.z - q_.z * omega.y),
        0.5f * ( q_.w * omega.y - q_.x * omega.z + q_.z * omega.x),
        0.5f * ( q_.w * omega.z + q_.x * omega.y - q_.y * omega.x),
    };

    q_.w += q_dot.w * dt;
    q_.x += q_dot.x * dt;
    q_.y += q_dot.y * dt;
    q_.z += q_dot.z * dt;
    q_ = q_.normalized();
}

}  // namespace stillpalm
