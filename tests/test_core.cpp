#include "ahrs_filter.hpp"
#include "level_monitor.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace stillpalm;

namespace {

int g_failures = 0;

void check_true(bool cond, const char* expr, int line) {
    if (!cond) {
        std::fprintf(stderr, "FAIL (line %d): %s\n", line, expr);
        ++g_failures;
    }
}

void check_near(float actual, float expected, float tol, const char* expr, int line) {
    if (std::fabs(actual - expected) > tol) {
        std::fprintf(stderr, "FAIL (line %d): %s -> got %.4f, expected %.4f (tol %.4f)\n",
                     line, expr, actual, expected, tol);
        ++g_failures;
    }
}

#define CHECK(expr) check_true((expr), #expr, __LINE__)
#define CHECK_NEAR(actual, expected, tol) check_near((actual), (expected), (tol), #actual, __LINE__)

Vec3 vec_from_pitch_deg(float pitch_deg) {
    const float rad = pitch_deg * kDegToRad;
    return {0.0f, std::sin(rad), std::cos(rad)};
}

// 1. Immediate gravity-aligned initialization on first valid accel sample
void test_immediate_init() {
    AhrsFilter ahrs;
    const Vec3 tilted_30 = vec_from_pitch_deg(30.0f);
    ahrs.update(tilted_30, {0.0f, 0.0f, 0.0f}, 0.01f);
    CHECK(ahrs.is_initialized());

    LevelMonitor mon;
    mon.tare({0.0f, 0.0f, 1.0f});
    auto res = mon.update(ahrs.gravity_body(), 10);
    CHECK_NEAR(res.snapshot.tilt_deg, 30.0f, 0.5f);
    std::printf("[PASS] test_immediate_init (tilt=%.2f deg)\n", res.snapshot.tilt_deg);
}

// 2. Yaw invariance: tare flat, rotate 90 deg and 180 deg around world Z -> tilt stays < 0.5 deg
void test_yaw_invariance() {
    AhrsFilter ahrs;
    LevelMonitor mon;

    ahrs.update({0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, 0.01f);
    mon.tare(ahrs.gravity_body());

    // Rotate 90 deg around world Z (90 dps for 1.0 s at 100 Hz)
    float max_tilt_90 = 0.0f;
    for (int i = 0; i < 100; ++i) {
        ahrs.update({0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 90.0f}, 0.01f);
        auto res = mon.update(ahrs.gravity_body(), static_cast<uint32_t>((i + 1) * 10));
        if (res.snapshot.tilt_deg > max_tilt_90) {
            max_tilt_90 = res.snapshot.tilt_deg;
        }
    }
    CHECK(max_tilt_90 < 0.5f);

    // Rotate another 90 deg (total 180 deg around world Z)
    float max_tilt_180 = 0.0f;
    for (int i = 0; i < 100; ++i) {
        ahrs.update({0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 90.0f}, 0.01f);
        auto res = mon.update(ahrs.gravity_body(), static_cast<uint32_t>(1000 + (i + 1) * 10));
        if (res.snapshot.tilt_deg > max_tilt_180) {
            max_tilt_180 = res.snapshot.tilt_deg;
        }
    }
    CHECK(max_tilt_180 < 0.5f);
    std::printf("[PASS] test_yaw_invariance (max90=%.3f deg, max180=%.3f deg)\n",
                max_tilt_90, max_tilt_180);
}

// 3. Arbitrary mounting tare: tare at 45 deg wrist tilt -> reads 0 deg; tilt 15 deg further -> reads ~15 deg
void test_arbitrary_mounting_tare() {
    AhrsFilter ahrs;
    LevelMonitor mon;

    // Initialize at 45 deg tilt around body X
    const Vec3 g_45 = vec_from_pitch_deg(45.0f);
    ahrs.update(g_45, {0.0f, 0.0f, 0.0f}, 0.01f);
    mon.tare(ahrs.gravity_body());

    auto res0 = mon.update(ahrs.gravity_body(), 10);
    CHECK_NEAR(res0.snapshot.tilt_deg, 0.0f, 0.1f);

    // Rotate 15 deg further around body X (15 dps for 1.0 s -> total 60 deg)
    for (int i = 0; i < 100; ++i) {
        const float angle = 45.0f + 15.0f * (static_cast<float>(i + 1) / 100.0f);
        ahrs.update(vec_from_pitch_deg(angle), {15.0f, 0.0f, 0.0f}, 0.01f);
    }

    auto res15 = mon.update(ahrs.gravity_body(), 1010);
    CHECK_NEAR(res15.snapshot.tilt_deg, 15.0f, 0.5f);

    // Also verify yaw around world Z while tilted at 45 deg stays near 0 deg relative to tare
    AhrsFilter ahrs_yaw;
    LevelMonitor mon_yaw;
    ahrs_yaw.update(g_45, {0.0f, 0.0f, 0.0f}, 0.01f);
    mon_yaw.tare(ahrs_yaw.gravity_body());
    // World-Z rotation of 90 dps expressed in body frame = 90 * g_45
    const Vec3 gyro_world_z = g_45 * 90.0f;
    float max_yaw_err = 0.0f;
    for (int i = 0; i < 100; ++i) {
        ahrs_yaw.update(g_45, gyro_world_z, 0.01f);
        auto r = mon_yaw.update(ahrs_yaw.gravity_body(), static_cast<uint32_t>((i + 1) * 10));
        if (r.snapshot.tilt_deg > max_yaw_err) {
            max_yaw_err = r.snapshot.tilt_deg;
        }
    }
    CHECK(max_yaw_err < 0.5f);

    std::printf("[PASS] test_arbitrary_mounting_tare (tare=%.3f deg, +15=%.2f deg, tilted_yaw_err=%.3f deg)\n",
                res0.snapshot.tilt_deg, res15.snapshot.tilt_deg, max_yaw_err);
}

// 4. Linear-acceleration rejection: inject 0.4g lateral accel with 0 dps gyro for 1.0 s -> tilt stays < 2.5 deg
void test_linear_accel_rejection() {
    AhrsFilter ahrs;
    LevelMonitor mon;

    ahrs.update({0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, 0.01f);
    mon.tare(ahrs.gravity_body());

    float max_tilt_04g = 0.0f;
    for (int i = 0; i < 100; ++i) {
        ahrs.update({0.4f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, 0.01f);
        auto res = mon.update(ahrs.gravity_body(), static_cast<uint32_t>((i + 1) * 10));
        if (res.snapshot.tilt_deg > max_tilt_04g) {
            max_tilt_04g = res.snapshot.tilt_deg;
        }
    }
    CHECK(max_tilt_04g < 2.5f);

    // Stronger sweep: 0.6g lateral (|accel| = 1.166g, dev > 0.12g -> Kp attenuated to 0)
    AhrsFilter ahrs2;
    LevelMonitor mon2;
    ahrs2.update({0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, 0.01f);
    mon2.tare(ahrs2.gravity_body());
    float max_tilt_06g = 0.0f;
    for (int i = 0; i < 100; ++i) {
        ahrs2.update({0.6f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, 0.01f);
        auto res = mon2.update(ahrs2.gravity_body(), static_cast<uint32_t>((i + 1) * 10));
        if (res.snapshot.tilt_deg > max_tilt_06g) {
            max_tilt_06g = res.snapshot.tilt_deg;
        }
    }
    CHECK(ahrs2.last_accel_weight() == 0.0f);
    CHECK(max_tilt_06g < 0.1f);

    std::printf("[PASS] test_linear_accel_rejection (0.4g_max=%.2f deg, 0.6g_max=%.3f deg)\n",
                max_tilt_04g, max_tilt_06g);
}

// 5. Hysteresis, cooldown, re-arm, and pause state transitions
void test_hysteresis_cooldown_rearm() {
    LevelMonitor mon;
    mon.set_preset(Preset::Practice);  // thresh=15, warn=10.5, hyst=3.75, rearm=11.25
    mon.tare({0.0f, 0.0f, 1.0f});

    CHECK_NEAR(mon.threshold_deg(), 15.0f, 0.01f);
    CHECK_NEAR(mon.warn_deg(), 10.5f, 0.01f);
    CHECK_NEAR(mon.hysteresis_deg(), 3.75f, 0.01f);

    // Level at 5 deg
    auto r1 = mon.update(vec_from_pitch_deg(5.0f), 100);
    CHECK(r1.snapshot.zone == ZoneState::Level);
    CHECK(!r1.chime_triggered);

    // Warn at 11 deg (>= 10.5, < 15)
    auto r2 = mon.update(vec_from_pitch_deg(11.0f), 200);
    CHECK(r2.snapshot.zone == ZoneState::Warn);
    CHECK(!r2.chime_triggered);

    // Trigger at 16 deg -> chime fires
    auto r3 = mon.update(vec_from_pitch_deg(16.0f), 300);
    CHECK(r3.snapshot.zone == ZoneState::Triggered);
    CHECK(r3.chime_triggered);
    CHECK(r3.snapshot.chime_count == 1);

    // Still above rearm (12.5 deg > 11.25 deg) -> stays Triggered, no chime
    auto r4 = mon.update(vec_from_pitch_deg(12.5f), 400);
    CHECK(r4.snapshot.zone == ZoneState::Triggered);
    CHECK(!r4.chime_triggered);

    // Held above 15 deg even past cooldown (1200 ms) -> does NOT spam chimes until re-armed
    auto r5 = mon.update(vec_from_pitch_deg(18.0f), 1200);
    CHECK(r5.snapshot.zone == ZoneState::Triggered);
    CHECK(!r5.chime_triggered);

    // Drop below rearm (10.0 deg < 11.25 deg) -> re-arms and enters Level
    auto r6 = mon.update(vec_from_pitch_deg(10.0f), 1300);
    CHECK(r6.snapshot.zone == ZoneState::Level);
    CHECK(!r6.chime_triggered);

    // Re-trigger at 16 deg (1350 - 300 = 1050 ms >= 600 ms) -> fires second chime
    auto r7 = mon.update(vec_from_pitch_deg(16.0f), 1350);
    CHECK(r7.snapshot.zone == ZoneState::Triggered);
    CHECK(r7.chime_triggered);
    CHECK(r7.snapshot.chime_count == 2);

    // Rapidly drop below rearm and re-trigger within 600 ms cooldown -> Triggered but NO chime
    auto r8 = mon.update(vec_from_pitch_deg(5.0f), 1500);
    CHECK(r8.snapshot.zone == ZoneState::Level);
    auto r9 = mon.update(vec_from_pitch_deg(16.0f), 1700);  // only 350 ms since 1350 ms
    CHECK(r9.snapshot.zone == ZoneState::Triggered);
    CHECK(!r9.chime_triggered);
    CHECK(r9.snapshot.chime_count == 2);

    // Drop below rearm and re-trigger after cooldown (>= 1950 ms) -> fires third chime
    mon.update(vec_from_pitch_deg(5.0f), 1900);
    auto r10 = mon.update(vec_from_pitch_deg(16.0f), 2000);
    CHECK(r10.snapshot.zone == ZoneState::Triggered);
    CHECK(r10.chime_triggered);
    CHECK(r10.snapshot.chime_count == 3);

    // Strict preset hysteresis floor check: max(2.5, 0.25*8 = 2.0) = 2.5 deg
    mon.set_preset(Preset::Strict);
    CHECK_NEAR(mon.hysteresis_deg(), 2.5f, 0.01f);

    // Paused suppresses chimes and reports Level
    mon.set_paused(true);
    auto r11 = mon.update(vec_from_pitch_deg(30.0f), 3000);
    CHECK(r11.snapshot.paused);
    CHECK(r11.snapshot.zone == ZoneState::Level);
    CHECK(!r11.chime_triggered);

    std::printf("[PASS] test_hysteresis_cooldown_rearm (chimes=%u)\n", r10.snapshot.chime_count);
}

}  // namespace

int main() {
    test_immediate_init();
    test_yaw_invariance();
    test_arbitrary_mounting_tare();
    test_linear_accel_rejection();
    test_hysteresis_cooldown_rearm();

    if (g_failures > 0) {
        std::fprintf(stderr, "\nFAILED: %d assertion(s) failed.\n", g_failures);
        return EXIT_FAILURE;
    }

    std::printf("\nALL HOST UNIT TESTS PASSED (5/5 suites).\n");
    return EXIT_SUCCESS;
}
