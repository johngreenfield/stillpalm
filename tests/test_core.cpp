#include "ahrs_filter.hpp"
#include "app_controller.hpp"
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

// 6. IndicatorMode reticle projection: RollingBall inverts both X and Y relative to SpiritLevel
void test_indicator_projection() {
    const Vec3 g_rel{0.3f, 0.4f, 0.866f};  // xy_mag = 0.5
    const Vec2 bubble = project_reticle(g_rel, 7.5f, 15.0f, IndicatorMode::SpiritLevel);
    const Vec2 ball   = project_reticle(g_rel, 7.5f, 15.0f, IndicatorMode::RollingBall);

    // At 7.5 / 15.0 = 0.5 radial fraction:
    // SpiritLevel: (+0.3/0.5 * 0.5, -0.4/0.5 * 0.5) = (+0.3, -0.4)
    CHECK_NEAR(bubble.x,  0.3f, 1e-4f);
    CHECK_NEAR(bubble.y, -0.4f, 1e-4f);

    // RollingBall: exact inversion on both axes -> (-0.3, +0.4)
    CHECK_NEAR(ball.x, -bubble.x, 1e-5f);
    CHECK_NEAR(ball.y, -bubble.y, 1e-5f);

    // Clamped to unit radius beyond threshold
    const Vec2 clamped = project_reticle({1.0f, 0.0f, 0.0f}, 40.0f, 15.0f, IndicatorMode::RollingBall);
    CHECK_NEAR(clamped.x, -1.0f, 1e-4f);
    CHECK_NEAR(clamped.y,  0.0f, 1e-4f);

    std::printf("[PASS] test_indicator_projection (bubble=[%.2f,%.2f], ball=[%.2f,%.2f])\n",
                bubble.x, bubble.y, ball.x, ball.y);
}

// 7. AppController 3-state machine (Active / Paused / TareMode) & release consumption after hold
void test_app_controller_state_machine() {
    AppController ctrl(Preset::Practice, AudioMode::Chime, IndicatorMode::RollingBall, 700);
    CHECK(ctrl.mode() == AppMode::Active);
    CHECK(!ctrl.chimes_suppressed());
    CHECK(ctrl.indicator_mode() == IndicatorMode::RollingBall);

    // BtnA short press (< 700 ms): Active -> Paused
    ctrl.update(true, false, 100);
    auto a1 = ctrl.update(false, false, 300);
    CHECK(a1.mode_changed);
    CHECK(ctrl.mode() == AppMode::Paused);
    CHECK(ctrl.chimes_suppressed());

    // BtnA long press (>= 700 ms) from Paused -> TareMode; release MUST be consumed (no tare!)
    ctrl.update(true, false, 1000);
    auto a2 = ctrl.update(true, false, 1700);
    CHECK(a2.mode_changed);
    CHECK(a2.play_tare_tink);
    CHECK(!a2.request_tare);
    CHECK(ctrl.mode() == AppMode::TareMode);
    CHECK(ctrl.chimes_suppressed());

    // Releasing BtnA after hold must NOT trigger a tare
    auto a3 = ctrl.update(false, false, 1800);
    CHECK(!a3.request_tare);
    CHECK(!a3.mode_changed);
    CHECK(ctrl.mode() == AppMode::TareMode);

    // Inside TareMode: BtnA short press triggers tare + TARED banner
    ctrl.update(true, false, 2000);
    auto a4 = ctrl.update(false, false, 2150);
    CHECK(a4.request_tare);
    CHECK(a4.play_tare_tink);
    CHECK(a4.banner == BannerNotice::Tared);
    CHECK(ctrl.mode() == AppMode::TareMode);

    // Inside TareMode: BtnB short press toggles RollingBall -> SpiritLevel (BUBBLE)
    ctrl.update(false, true, 2300);
    auto b1 = ctrl.update(false, false, 2450);
    CHECK(b1.settings_changed);
    CHECK(b1.banner == BannerNotice::Bubble);
    CHECK(ctrl.indicator_mode() == IndicatorMode::SpiritLevel);

    // Toggle back SpiritLevel -> RollingBall (BALL)
    ctrl.update(false, true, 2600);
    auto b2 = ctrl.update(false, false, 2750);
    CHECK(b2.settings_changed);
    CHECK(b2.banner == BannerNotice::Ball);
    CHECK(ctrl.indicator_mode() == IndicatorMode::RollingBall);

    // Inside TareMode: BtnB long press cycles AudioMode (Chime -> Soft) and consumes release
    ctrl.update(false, true, 3000);
    auto b3 = ctrl.update(false, true, 3700);
    CHECK(b3.settings_changed);
    CHECK(b3.play_tare_tink);
    CHECK(ctrl.audio_mode() == AudioMode::Soft);
    auto b4 = ctrl.update(false, false, 3800);
    CHECK(!b4.settings_changed);
    CHECK(ctrl.indicator_mode() == IndicatorMode::RollingBall);  // Release did NOT toggle indicator!

    // BtnA long press exits TareMode back to prior state (Paused) and consumes release
    ctrl.update(true, false, 4000);
    auto a5 = ctrl.update(true, false, 4700);
    CHECK(a5.mode_changed);
    CHECK(a5.play_tare_tink);
    CHECK(ctrl.mode() == AppMode::Paused);
    auto a6 = ctrl.update(false, false, 4800);
    CHECK(!a6.mode_changed);
    CHECK(ctrl.mode() == AppMode::Paused);  // Release did NOT toggle to Active!

    // BtnA short press resumes Active
    ctrl.update(true, false, 5000);
    auto a7 = ctrl.update(false, false, 5150);
    CHECK(a7.mode_changed);
    CHECK(ctrl.mode() == AppMode::Active);
    CHECK(!ctrl.chimes_suppressed());

    // Normal mode: BtnB short press cycles Preset (Practice -> Relaxed -> Strict)
    ctrl.update(false, true, 5300);
    auto b5 = ctrl.update(false, false, 5450);
    CHECK(b5.settings_changed);
    CHECK(ctrl.preset() == Preset::Relaxed);

    // Enter TareMode from Active and exit -> restores Active
    ctrl.update(true, false, 6000);
    ctrl.update(true, false, 6700);
    CHECK(ctrl.mode() == AppMode::TareMode);
    ctrl.update(false, false, 6800);
    ctrl.update(true, false, 7000);
    ctrl.update(true, false, 7700);
    CHECK(ctrl.mode() == AppMode::Active);
    auto a8 = ctrl.update(false, false, 7800);
    CHECK(!a8.mode_changed);
    CHECK(ctrl.mode() == AppMode::Active);

    std::printf("[PASS] test_app_controller_state_machine\n");
}

}  // namespace

int main() {
    test_immediate_init();
    test_yaw_invariance();
    test_arbitrary_mounting_tare();
    test_linear_accel_rejection();
    test_hysteresis_cooldown_rearm();
    test_indicator_projection();
    test_app_controller_state_machine();

    if (g_failures > 0) {
        std::fprintf(stderr, "\nFAILED: %d assertion(s) failed.\n", g_failures);
        return EXIT_FAILURE;
    }

    std::printf("\nALL HOST UNIT TESTS PASSED (7/7 suites).\n");
    return EXIT_SUCCESS;
}
