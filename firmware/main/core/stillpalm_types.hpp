#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace stillpalm {

inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kDegToRad = kPi / 180.0f;
inline constexpr float kRadToDeg = 180.0f / kPi;

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    constexpr Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }

    constexpr float dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }

    constexpr Vec3 cross(const Vec3& o) const {
        return {
            y * o.z - z * o.y,
            z * o.x - x * o.z,
            x * o.y - y * o.x,
        };
    }

    constexpr float norm_sq() const { return x * x + y * y + z * z; }
    float norm() const { return std::sqrt(norm_sq()); }

    Vec3 normalized() const {
        const float n = norm();
        if (n <= 1e-6f) {
            return {0.0f, 0.0f, 1.0f};
        }
        const float inv = 1.0f / n;
        return {x * inv, y * inv, z * inv};
    }
};

struct Quat {
    float w = 1.0f;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr Quat conjugate() const { return {w, -x, -y, -z}; }

    constexpr Quat operator*(const Quat& r) const {
        return {
            w * r.w - x * r.x - y * r.y - z * r.z,
            w * r.x + x * r.w + y * r.z - z * r.y,
            w * r.y - x * r.z + y * r.w + z * r.x,
            w * r.z + x * r.y - y * r.x + z * r.w,
        };
    }

    Quat normalized() const {
        const float n = std::sqrt(w * w + x * x + y * y + z * z);
        if (n <= 1e-6f) {
            return {1.0f, 0.0f, 0.0f, 0.0f};
        }
        const float inv = 1.0f / n;
        return {w * inv, x * inv, y * inv, z * inv};
    }

    // Rotate vector v by unit quaternion q: q * (0, v) * q^-1
    Vec3 rotate(const Vec3& v) const {
        const Vec3 qv{x, y, z};
        const Vec3 t = qv.cross(v) * 2.0f;
        return v + (t * w) + qv.cross(t);
    }

    // Shortest-arc unit quaternion mapping unit/non-zero vector `from` to `to`.
    static Quat from_two_vectors(const Vec3& from_in, const Vec3& to_in) {
        const Vec3 f = from_in.normalized();
        const Vec3 t = to_in.normalized();
        const float d = std::clamp(f.dot(t), -1.0f, 1.0f);

        if (d > 0.999999f) {
            return {1.0f, 0.0f, 0.0f, 0.0f};
        }
        if (d < -0.999999f) {
            // 180-degree rotation around any axis orthogonal to `f`.
            Vec3 ortho = (std::fabs(f.x) < 0.9f) ? Vec3{1.0f, 0.0f, 0.0f}
                                                 : Vec3{0.0f, 1.0f, 0.0f};
            Vec3 axis = f.cross(ortho).normalized();
            return {0.0f, axis.x, axis.y, axis.z};
        }

        const Vec3 c = f.cross(t);
        return Quat{1.0f + d, c.x, c.y, c.z}.normalized();
    }
};

enum class Preset : uint8_t {
    Strict = 0,
    Practice = 1,
    Relaxed = 2,
};

constexpr float preset_threshold_deg(Preset p) {
    switch (p) {
        case Preset::Strict:   return 8.0f;
        case Preset::Practice: return 15.0f;
        case Preset::Relaxed:  return 25.0f;
        default:               return 15.0f;
    }
}

constexpr const char* preset_name(Preset p) {
    switch (p) {
        case Preset::Strict:   return "Strict";
        case Preset::Practice: return "Practice";
        case Preset::Relaxed:  return "Relaxed";
        default:               return "Practice";
    }
}

constexpr Preset next_preset(Preset p) {
    switch (p) {
        case Preset::Strict:   return Preset::Practice;
        case Preset::Practice: return Preset::Relaxed;
        case Preset::Relaxed:  return Preset::Strict;
        default:               return Preset::Practice;
    }
}

constexpr bool is_valid_preset(uint8_t raw) {
    return raw <= static_cast<uint8_t>(Preset::Relaxed);
}

enum class AudioMode : uint8_t {
    Chime = 0,
    Soft = 1,
    Mute = 2,
};

constexpr const char* audio_mode_badge(AudioMode m) {
    switch (m) {
        case AudioMode::Chime: return "BELL";
        case AudioMode::Soft:  return "SOFT";
        case AudioMode::Mute:  return "MUTE";
        default:               return "BELL";
    }
}

constexpr AudioMode next_audio_mode(AudioMode m) {
    switch (m) {
        case AudioMode::Chime: return AudioMode::Soft;
        case AudioMode::Soft:  return AudioMode::Mute;
        case AudioMode::Mute:  return AudioMode::Chime;
        default:               return AudioMode::Chime;
    }
}

constexpr bool is_valid_audio_mode(uint8_t raw) {
    return raw <= static_cast<uint8_t>(AudioMode::Mute);
}

enum class IndicatorMode : uint8_t {
    RollingBall = 0,
    SpiritLevel = 1,
};

constexpr const char* indicator_mode_label(IndicatorMode m) {
    switch (m) {
        case IndicatorMode::RollingBall: return "BALL";
        case IndicatorMode::SpiritLevel: return "BUBBLE";
        default:                         return "BALL";
    }
}

constexpr IndicatorMode next_indicator_mode(IndicatorMode m) {
    return (m == IndicatorMode::RollingBall) ? IndicatorMode::SpiritLevel
                                             : IndicatorMode::RollingBall;
}

constexpr bool is_valid_indicator_mode(uint8_t raw) {
    return raw <= static_cast<uint8_t>(IndicatorMode::SpiritLevel);
}

enum class AppMode : uint8_t {
    Active = 0,
    Paused = 1,
    TareMode = 2,
};

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

// Project tared relative gravity/up vector into normalized reticle coordinates in [-1, 1].
// - SpiritLevel: moves toward the elevated (high) side like an air bubble.
// - RollingBall: moves toward the dipped (low) side like a rolling Baoding ball.
inline Vec2 project_reticle(const Vec3& g_rel,
                            float tilt_deg,
                            float threshold_deg,
                            IndicatorMode mode) {
    const float xy_mag = std::hypot(g_rel.x, g_rel.y);
    if (xy_mag <= 1e-4f) {
        return {0.0f, 0.0f};
    }
    const float frac = std::clamp(tilt_deg / std::max(threshold_deg, 1.0f), 0.0f, 1.0f);
    const float sign = (mode == IndicatorMode::SpiritLevel) ? 1.0f : -1.0f;
    return {
        sign * (g_rel.x / xy_mag) * frac,
        sign * (-g_rel.y / xy_mag) * frac,
    };
}

enum class ZoneState : uint8_t {
    Level = 0,
    Warn = 1,
    Triggered = 2,
};

struct LevelSnapshot {
    Vec3 g_rel{0.0f, 0.0f, 1.0f};
    float tilt_deg = 0.0f;
    float threshold_deg = 15.0f;
    ZoneState zone = ZoneState::Level;
    Preset preset = Preset::Practice;
    bool paused = false;
    bool tared = false;
    bool imu_ok = false;
    bool stationary = false;
    int32_t battery_pct = -1;
    uint32_t chime_count = 0;
    uint32_t last_chime_ms = 0;
    uint32_t sample_count = 0;
};

}  // namespace stillpalm
