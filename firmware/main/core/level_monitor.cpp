#include "level_monitor.hpp"

#include <algorithm>
#include <cmath>

namespace stillpalm {

void LevelMonitor::set_preset(Preset preset) {
    preset_ = preset;
    // Re-evaluate cleanly from armed state if preset changes.
    if (zone_ == ZoneState::Triggered) {
        zone_ = ZoneState::Level;
        armed_ = true;
    }
}

void LevelMonitor::set_paused(bool paused) {
    paused_ = paused;
    if (paused_) {
        zone_ = ZoneState::Level;
        armed_ = true;
    }
}

void LevelMonitor::tare(const Vec3& g_body) {
    g_ref_ = g_body.normalized();
    q_align_ = Quat::from_two_vectors(g_ref_, Vec3{0.0f, 0.0f, 1.0f});
    tared_ = true;
    zone_ = ZoneState::Level;
    armed_ = true;
}

float LevelMonitor::hysteresis_deg() const {
    const float thresh = threshold_deg();
    return std::max(kMinHysteresisDeg, kHysteresisRatio * thresh);
}

LevelMonitor::UpdateResult LevelMonitor::update(const Vec3& g_body,
                                                uint32_t now_ms,
                                                bool imu_ok,
                                                bool stationary) {
    ++sample_count_;

    const Vec3 g_curr = g_body.normalized();
    const Vec3 g_rel = q_align_.rotate(g_curr).normalized();

    const float xy_mag = std::hypot(g_rel.x, g_rel.y);
    const float tilt_deg = std::atan2(xy_mag, g_rel.z) * kRadToDeg;

    const float thresh = threshold_deg();
    const float rearm = thresh - hysteresis_deg();
    const float warn = warn_deg();

    bool chime_triggered = false;

    if (paused_ || !imu_ok) {
        zone_ = ZoneState::Level;
        armed_ = true;
    } else if (!armed_) {
        // Currently in Triggered state; wait for tilt to drop below rearm threshold.
        if (tilt_deg < rearm) {
            armed_ = true;
            zone_ = (tilt_deg >= warn) ? ZoneState::Warn : ZoneState::Level;
        } else {
            zone_ = ZoneState::Triggered;
        }
    } else {
        // Armed: check trigger, warn, or level.
        if (tilt_deg >= thresh) {
            zone_ = ZoneState::Triggered;
            armed_ = false;
            const bool cooldown_ok = !has_chimed_ || ((now_ms - last_chime_ms_) >= cooldown_ms_);
            if (cooldown_ok) {
                chime_triggered = true;
                has_chimed_ = true;
                last_chime_ms_ = now_ms;
                ++chime_count_;
            }
        } else if (tilt_deg >= warn) {
            zone_ = ZoneState::Warn;
        } else {
            zone_ = ZoneState::Level;
        }
    }

    UpdateResult res{};
    res.chime_triggered = chime_triggered;
    res.snapshot.g_rel = g_rel;
    res.snapshot.tilt_deg = tilt_deg;
    res.snapshot.threshold_deg = thresh;
    res.snapshot.zone = zone_;
    res.snapshot.preset = preset_;
    res.snapshot.paused = paused_;
    res.snapshot.tared = tared_;
    res.snapshot.imu_ok = imu_ok;
    res.snapshot.stationary = stationary;
    res.snapshot.chime_count = chime_count_;
    res.snapshot.last_chime_ms = last_chime_ms_;
    res.snapshot.sample_count = sample_count_;
    return res;
}

}  // namespace stillpalm
