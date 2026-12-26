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
constexpr uint16_t kColTareCyan    = 0x07FF;  // Cyan

constexpr uint32_t kTareFlashMs    = 300;
constexpr uint32_t kBannerMs       = 1000;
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

void LevelUI::notify_banner(BannerNotice notice, uint32_t now_ms) {
    if (notice == BannerNotice::None) {
        return;
    }
    banner_notice_ = notice;
    banner_until_ms_ = now_ms + kBannerMs;
    if (notice == BannerNotice::Tared) {
        tare_flash_until_ms_ = now_ms + kTareFlashMs;
    }
}

void LevelUI::notify_chime(uint32_t now_ms) {
    chime_flash_until_ms_ = now_ms + kChimeFlashMs;
}

void LevelUI::render(const LevelSnapshot& snap,
                     AppMode app_mode,
                     IndicatorMode indicator_mode,
                     AudioMode audio_mode,
                     uint32_t now_ms) {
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

    // --- 2. Center spirit-level / rolling-ball reticle ---
    const int32_t cx = width_ / 2;
    const int32_t cy = (height_ >= 200) ? 108 : (height_ / 2);
    const int32_t outer_r = (width_ >= 120) ? 52 : (width_ / 2 - 6);
    const int32_t warn_r = static_cast<int32_t>(outer_r * 0.70f);
    const int32_t dot_r = (width_ >= 120) ? 10 : 7;

    const bool in_tare = (app_mode == AppMode::TareMode);
    const bool in_paused = (app_mode == AppMode::Paused);
    const bool tare_flashing = (now_ms < tare_flash_until_ms_);
    const bool chime_flashing = (!in_tare && !in_paused && now_ms < chime_flash_until_ms_);

    uint16_t dot_col = kColLevel;
    if (!snap.imu_ok || in_paused) {
        dot_col = kColPaused;
    } else if (in_tare) {
        dot_col = kColTareCyan;
    } else if (snap.zone == ZoneState::Triggered) {
        dot_col = kColTriggered;
    } else if (snap.zone == ZoneState::Warn) {
        dot_col = kColWarn;
    }

    // Crosshairs
    canvas_.drawFastHLine(cx - outer_r + 4, cy, (outer_r - 4) * 2, kColDimLine);
    canvas_.drawFastVLine(cx, cy - outer_r + 4, (outer_r - 4) * 2, kColDimLine);

    // Inner warning ring (70% of threshold)
    canvas_.drawCircle(cx, cy, warn_r, kColWarnRing);

    // Center bullseye dot
    canvas_.drawCircle(cx, cy, 3, kColDimLine);

    // Outer threshold ring (cyan in TareMode / tare flash, red on chime/trigger, amber on warn)
    uint16_t ring_col = kColMuted;
    if (in_tare || tare_flashing) {
        ring_col = kColTareCyan;
    } else if (chime_flashing || (!in_paused && snap.zone == ZoneState::Triggered)) {
        ring_col = kColTriggered;
    } else if (!in_paused && snap.zone == ZoneState::Warn) {
        ring_col = kColWarn;
    }
    canvas_.drawCircle(cx, cy, outer_r, ring_col);
    canvas_.drawCircle(cx, cy, outer_r - 1, ring_col);
    if (tare_flashing || chime_flashing) {
        canvas_.drawCircle(cx, cy, outer_r - 2, ring_col);
    }

    // Project (g_rel.x, g_rel.y) according to RollingBall vs SpiritLevel indicator mode
    const Vec2 target = project_reticle(snap.g_rel, snap.tilt_deg, snap.threshold_deg, indicator_mode);

    // Light visual smoothing at 30 Hz (responsive, zero jitter).
    constexpr float kAlpha = 0.45f;
    dot_nx_ += (target.x - dot_nx_) * kAlpha;
    dot_ny_ += (target.y - dot_ny_) * kAlpha;

    const float max_travel = static_cast<float>(outer_r - dot_r - 2);
    const int32_t bx = cx + static_cast<int32_t>(std::lround(dot_nx_ * max_travel));
    const int32_t by = cy + static_cast<int32_t>(std::lround(dot_ny_ * max_travel));

    if (indicator_mode == IndicatorMode::RollingBall) {
        // Solid weighted ball with crisp specular highlight
        canvas_.fillCircle(bx, by, dot_r, dot_col);
        canvas_.drawCircle(bx, by, dot_r, kColText);
        canvas_.fillCircle(bx - dot_r / 3, by - dot_r / 3, 2, kColText);
    } else {
        // Hollow/outlined spirit-level air bubble ring
        canvas_.fillCircle(bx, by, dot_r, kColBg);
        canvas_.drawCircle(bx, by, dot_r, dot_col);
        canvas_.drawCircle(bx, by, dot_r - 1, dot_col);
        canvas_.fillCircle(bx - dot_r / 3, by - dot_r / 3, 1, kColText);
    }

    // --- 3. Bottom readout, status banner, and contextual footer hints ---
    const int32_t y_readout = (height_ >= 200) ? 174 : (height_ - 40);
    char tilt_buf[16];
    std::snprintf(tilt_buf, sizeof(tilt_buf), "%.1f", snap.tilt_deg);

    canvas_.setTextSize(3);
    const int32_t char_w = 18;  // 6px * 3
    const int32_t num_w = static_cast<int32_t>(std::strlen(tilt_buf)) * char_w;
    const int32_t total_w = num_w + 10;
    const int32_t tx = (width_ - total_w) / 2;

    const uint16_t num_col = in_paused ? kColPaused : kColText;
    canvas_.setTextColor(num_col, kColBg);
    canvas_.setCursor(tx, y_readout);
    canvas_.print(tilt_buf);
    draw_degree_mark(canvas_, tx + num_w + 5, y_readout + 4, 3, num_col);

    // Status banner
    const char* status_str = "LEVEL";
    uint16_t status_col = kColLevel;
    const bool banner_active = (banner_notice_ != BannerNotice::None) && (now_ms < banner_until_ms_);

    if (!snap.imu_ok) {
        status_str = "NO IMU";
        status_col = kColTriggered;
    } else if (banner_active) {
        switch (banner_notice_) {
            case BannerNotice::Tared:  status_str = "TARED";  break;
            case BannerNotice::Ball:   status_str = "BALL";   break;
            case BannerNotice::Bubble: status_str = "BUBBLE"; break;
            default:                   status_str = "LEVEL";  break;
        }
        status_col = kColTareCyan;
    } else if (in_tare) {
        status_str = "TARE MODE";
        status_col = kColTareCyan;
    } else if (in_paused) {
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

    // Contextual footer hint
    if (height_ >= 200) {
        canvas_.setTextSize(1);
        canvas_.setTextColor(in_tare ? kColTareCyan : kColMuted, kColBg);
        const char* hint = in_tare   ? "A:Tare Hold:Done"
                         : in_paused ? "A:Play  Hold:Tare"
                                     : "A:Pause Hold:Tare";
        const int32_t hw = static_cast<int32_t>(std::strlen(hint)) * 6;
        canvas_.setCursor((width_ - hw) / 2, height_ - 13);
        canvas_.print(hint);
    }

    canvas_.pushSprite(0, 0);
}

}  // namespace stillpalm
