#pragma once

#include "stillpalm_types.hpp"

namespace stillpalm {

// Yaw-invariant gravity-vector tare + tilt threshold state machine with
// hysteresis and cooldown.
class LevelMonitor {
public:
    static constexpr uint32_t kDefaultCooldownMs = 600;
    static constexpr float kWarnRatio = 0.70f;
    static constexpr float kMinHysteresisDeg = 2.5f;
    static constexpr float kHysteresisRatio = 0.25f;

    LevelMonitor() = default;

    void set_preset(Preset preset);
    Preset preset() const { return preset_; }

    void set_paused(bool paused);
    bool is_paused() const { return paused_; }

    void set_cooldown_ms(uint32_t cooldown_ms) { cooldown_ms_ = cooldown_ms; }

    // Capture current body-frame world-up vector as the 0-degree reference.
    void tare(const Vec3& g_body);
    bool is_tared() const { return tared_; }

    struct UpdateResult {
        LevelSnapshot snapshot{};
        bool chime_triggered = false;
    };

    UpdateResult update(const Vec3& g_body,
                        uint32_t now_ms,
                        bool imu_ok = true,
                        bool stationary = false);

    float threshold_deg() const { return preset_threshold_deg(preset_); }
    float hysteresis_deg() const;
    float warn_deg() const { return threshold_deg() * kWarnRatio; }

private:
    Preset preset_ = Preset::Practice;
    bool paused_ = false;
    bool tared_ = false;
    Vec3 g_ref_{0.0f, 0.0f, 1.0f};
    Quat q_align_{1.0f, 0.0f, 0.0f, 0.0f};

    ZoneState zone_ = ZoneState::Level;
    bool armed_ = true;
    bool has_chimed_ = false;
    uint32_t cooldown_ms_ = kDefaultCooldownMs;
    uint32_t last_chime_ms_ = 0;
    uint32_t chime_count_ = 0;
    uint32_t sample_count_ = 0;
};

}  // namespace stillpalm
