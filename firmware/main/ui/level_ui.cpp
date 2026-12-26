#include "ui/level_ui.hpp"

#include <esp_log.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace stillpalm {

namespace {

constexpr const char* TAG = "SP_UI";

// 16-bit RGB565 palette tuned for high contrast on 135x240 IPS displays.
constexpr uint16_t kColBg          = 0x0841;  // Deep charcoal
constexpr uint16_t kColTopBar      = 0x10A2;  // Subtle dark slate
constexpr uint16_t kColPillBg      = 0x2145;  // Badge pill fill
constexpr uint16_t kColText        = 0xFFFF;  // Pure white
constexpr uint16_t kColMuted       = 0x8410;  // Medium grey
constexpr uint16_t kColDimLine     = 0x3186;  // Subtle crosshair/ring
constexpr uint16_t kColWarnRing    = 0x4228;  // Inner warning ring
constexpr uint16_t kColLevel       = 0x07E8;  // Vibrant green
constexpr uint16_t kColWarn        = 0xFD20;  // Warm amber
constexpr uint16_t kColTriggered   = 0xF800;  // Bright red
constexpr uint16_t kColPaused      = 0x6B4D;  // Muted grey
constexpr uint16_t kColTareFlash   = 0x07FF;  // Cyan

constexpr uint32_t kTareFlashMs    = 280;
constexpr uint32_t kTareBannerMs   = 900;
constexpr uint32_t kChimeFlashMs   = 350;

void draw_degree_mark(M5Canvas& c, int32_t x, int32_t y, int32_t r, uint16_t col) {
    c.drawCircle(x, y, r, col);
    if (r >= 3) {
        c.drawCircle(x, y, r - 1, col);
    }
}

}  // namespace

bool LevelUI::init() {
    M5.Display.setRotation(0);
    M5.Display.fillScreen(kColBg);

    width_ = M5.Display.width();
    height_ = M5.Display.height();

    canvas_.setColorDepth(16);
    sprite_ok_ = (canvas_.createSprite(width_, height_) != nullptr);
    if (!sprite_ok_) {
        ESP_LOGE(TAG, "Failed to allocate %ldx%ld M5Canvas sprite",
                 static_cast<long>(width_), static_cast<long>(height_));
        return false;
    }

    canvas_.setTextWrap(false);
    ESP_LOGI(TAG, "UI initialized (%ldx%ld 16-bit M5Canvas)",
             static_cast<long>(width_), static_cast<long>(height_));
    return true;
}

void LevelUI::notify_tare(uint32_t now_ms) {
    tare_flash_until_ms_ = now_ms + kTareFlashMs;
    tare_banner_until_ms_ = now_ms + kTareBannerMs;
}

void LevelUI::notify_chime(uint32_t now_ms) {
    chime_flash_until_ms_ = now_ms + kChimeFlashMs;
}

void LevelUI::render(const LevelSnapshot& snap, AudioMode audio_mode, uint32_t now_ms) {
    if (!sprite_ok_) {
        return;
    }

    canvas_.fillSprite(kColBg);

    // --- 1. Top status bar (y = 0..23) ---
    canvas_.fillRect(0, 0, width_, 24, kColTopBar);
    canvas_.drawFastHLine(0, 24, width_, kColDimLine);

    canvas_.setTextSize(1);

    // Preset pill (left)
    const int thresh_int = static_cast<int>(std::lround(snap.threshold_deg));
    char preset_buf[12];
    std::snprintf(preset_buf, sizeof(preset_buf), "%d", thresh_int);
    canvas_.fillRoundRect(4, 4, 34, 16, 4, kColPillBg);
    canvas_.setTextColor(kColText, kColPillBg);
    const int32_t p_tx = (thresh_int < 10) ? 14 : 10;
    canvas_.setCursor(p_tx, 8);
    canvas_.print(preset_buf);
    draw_degree_mark(canvas_, p_tx + static_cast<int32_t>(std::strlen(preset_buf)) * 6 + 3, 9, 2, kColText);

    // Audio mode pill (center)
    const char* audio_str = audio_mode_badge(audio_mode);
    const uint16_t audio_col = (audio_mode == AudioMode::Mute) ? kColMuted : kColText;
    canvas_.fillRoundRect(44, 4, 42, 16, 4, kColPillBg);
    canvas_.setTextColor(audio_col, kColPillBg);
    canvas_.setCursor(53, 8);
    canvas_.print(audio_str);

    // Battery % (right, omit unreliable CHG label)
    char bat_buf[12];
    if (snap.battery_pct >= 0) {
        std::snprintf(bat_buf, sizeof(bat_buf), "%ld%%", static_cast<long>(snap.battery_pct));
    } else {
        std::snprintf(bat_buf, sizeof(bat_buf), "--%%");
    }
    const uint16_t bat_col = (snap.battery_pct >= 0 && snap.battery_pct <= 20) ? kColTriggered : kColText;
    canvas_.setTextColor(bat_col, kColTopBar);
    const int32_t bat_w = static_cast<int32_t>(std::strlen(bat_buf)) * 6;
    canvas_.setCursor(width_ - bat_w - 5, 8);
    canvas_.print(bat_buf);

    // --- 2. Center spirit-level reticle ---
    const int32_t cx = width_ / 2;
    const int32_t cy = (height_ >= 200) ? 108 : (height_ / 2);
    const int32_t outer_r = (width_ >= 120) ? 52 : (width_ / 2 - 6);
    const int32_t warn_r = static_cast<int32_t>(outer_r * 0.70f);
    const int32_t bubble_r = (width_ >= 120) ? 10 : 7;

    const bool tare_flashing = (now_ms < tare_flash_until_ms_);
    const bool chime_flashing = (now_ms < chime_flash_until_ms_);

    uint16_t zone_col = kColLevel;
    if (snap.paused || !snap.imu_ok) {
        zone_col = kColPaused;
    } else if (snap.zone == ZoneState::Triggered) {
        zone_col = kColTriggered;
    } else if (snap.zone == ZoneState::Warn) {
        zone_col = kColWarn;
    }

    // Crosshairs
    canvas_.drawFastHLine(cx - outer_r + 4, cy, (outer_r - 4) * 2, kColDimLine);
    canvas_.drawFastVLine(cx, cy - outer_r + 4, (outer_r - 4) * 2, kColDimLine);

    // Inner warning ring (70% of threshold)
    canvas_.drawCircle(cx, cy, warn_r, kColWarnRing);

    // Center bullseye dot
    canvas_.drawCircle(cx, cy, 3, kColDimLine);

    // Outer threshold ring (thickened + colored on tare or chime flash)
    uint16_t ring_col = kColMuted;
    if (tare_flashing) {
        ring_col = kColTareFlash;
    } else if (chime_flashing || (!snap.paused && snap.zone == ZoneState::Triggered)) {
        ring_col = kColTriggered;
    } else if (!snap.paused && snap.zone == ZoneState::Warn) {
        ring_col = kColWarn;
    }
    canvas_.drawCircle(cx, cy, outer_r, ring_col);
    canvas_.drawCircle(cx, cy, outer_r - 1, ring_col);
    if (tare_flashing || chime_flashing) {
        canvas_.drawCircle(cx, cy, outer_r - 2, ring_col);
    }

    // Compute normalized bubble target in [-1, 1] from (g_rel.x, g_rel.y)
    const float xy_mag = std::hypot(snap.g_rel.x, snap.g_rel.y);
    const float frac = std::clamp(snap.tilt_deg / std::max(snap.threshold_deg, 1.0f), 0.0f, 1.0f);
    float target_nx = 0.0f;
    float target_ny = 0.0f;
    if (xy_mag > 1e-4f) {
        // Bubble floats toward the elevated edge (classic spirit level).
        target_nx = (snap.g_rel.x / xy_mag) * frac;
        target_ny = (-snap.g_rel.y / xy_mag) * frac;
    }

    // Light visual smoothing at 30 Hz (responsive, zero jitter).
    constexpr float kAlpha = 0.45f;
    bubble_nx_ += (target_nx - bubble_nx_) * kAlpha;
    bubble_ny_ += (target_ny - bubble_ny_) * kAlpha;

    const float max_travel = static_cast<float>(outer_r - bubble_r - 2);
    const int32_t bx = cx + static_cast<int32_t>(std::lround(bubble_nx_ * max_travel));
    const int32_t by = cy + static_cast<int32_t>(std::lround(bubble_ny_ * max_travel));

    canvas_.fillCircle(bx, by, bubble_r, zone_col);
    canvas_.drawCircle(bx, by, bubble_r, kColText);
    // Subtle highlight inside bubble
    canvas_.fillCircle(bx - bubble_r / 3, by - bubble_r / 3, 2, kColText);

    // --- 3. Bottom readout, status banner, and control hints ---
    const int32_t y_readout = (height_ >= 200) ? 174 : (height_ - 40);
    char tilt_buf[16];
    std::snprintf(tilt_buf, sizeof(tilt_buf), "%.1f", snap.tilt_deg);

    canvas_.setTextSize(3);
    const int32_t char_w = 18;  // 6px * 3
    const int32_t num_w = static_cast<int32_t>(std::strlen(tilt_buf)) * char_w;
    const int32_t total_w = num_w + 10;
    const int32_t tx = (width_ - total_w) / 2;

    canvas_.setTextColor(snap.paused ? kColPaused : kColText, kColBg);
    canvas_.setCursor(tx, y_readout);
    canvas_.print(tilt_buf);
    draw_degree_mark(canvas_, tx + num_w + 5, y_readout + 4, 3,
                     snap.paused ? kColPaused : kColText);

    // Status banner
    const char* status_str = "LEVEL";
    uint16_t status_col = kColLevel;
    if (!snap.imu_ok) {
        status_str = "NO IMU";
        status_col = kColTriggered;
    } else if (now_ms < tare_banner_until_ms_) {
        status_str = "TARED";
        status_col = kColTareFlash;
    } else if (snap.paused) {
        status_str = "PAUSED";
        status_col = kColPaused;
    } else if (snap.zone == ZoneState::Triggered) {
        status_str = "TILT";
        status_col = kColTriggered;
    } else if (snap.zone == ZoneState::Warn) {
        status_str = "WARN";
        status_col = kColWarn;
    }

    canvas_.setTextSize(2);
    const int32_t sw = static_cast<int32_t>(std::strlen(status_str)) * 12;
    canvas_.setTextColor(status_col, kColBg);
    canvas_.setCursor((width_ - sw) / 2, y_readout + 28);
    canvas_.print(status_str);

    // Compact control hint at bottom
    if (height_ >= 200) {
        canvas_.setTextSize(1);
        canvas_.setTextColor(kColMuted, kColBg);
        const char* hint = "A:Tare  B:Mode";
        const int32_t hw = static_cast<int32_t>(std::strlen(hint)) * 6;
        canvas_.setCursor((width_ - hw) / 2, height_ - 13);
        canvas_.print(hint);
    }

    canvas_.pushSprite(0, 0);
}

}  // namespace stillpalm
