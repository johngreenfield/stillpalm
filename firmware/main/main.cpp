#include "audio/audio_feedback.hpp"
#include "core/settings.hpp"
#include "core/stillpalm_types.hpp"
#include "imu/imu_task.hpp"
#include "ui/level_ui.hpp"

#include <M5Unified.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace {

constexpr const char* TAG = "SP_MAIN";

constexpr uint32_t kUiPeriodMs       = 33;     // ~30 Hz display loop
constexpr uint32_t kHoldThreshMs     = 700;    // Long-press threshold
constexpr uint32_t kAutoDimMs        = 30000;  // 30 s stationary or paused
constexpr uint8_t  kBrightnessNormal = 180;
constexpr uint8_t  kBrightnessDim    = 28;

uint32_t millis_now() {
    return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

const char* board_to_string(m5::board_t board) {
    switch (board) {
        case m5::board_t::board_M5StickS3:     return "M5StickS3";
        case m5::board_t::board_M5StickCPlus2: return "M5StickCPlus2";
        case m5::board_t::board_M5StickCPlus:  return "M5StickCPlus";
        case m5::board_t::board_M5StickC:      return "M5StickC";
        default:                               return "Other";
    }
}

}  // namespace

extern "C" void app_main(void) {
    auto cfg = M5.config();
    cfg.internal_imu = true;
    cfg.internal_spk = true;
    M5.begin(cfg);

    M5.Display.setBrightness(kBrightnessNormal);
    M5.BtnA.setHoldThresh(kHoldThreshMs);
    M5.BtnB.setHoldThresh(kHoldThreshMs);

    ESP_LOGI(TAG, "StillPalm v0.1.0 boot (board=%s id=%d, %ldx%ld)",
             board_to_string(M5.getBoard()),
             static_cast<int>(M5.getBoard()),
             static_cast<long>(M5.Display.width()),
             static_cast<long>(M5.Display.height()));

    stillpalm::SettingsStore store;
    store.init();
    stillpalm::AppSettings settings = store.load();

    stillpalm::AudioFeedback audio;
    audio.init(settings.audio_mode);

    stillpalm::LevelUI ui;
    ui.init();

    stillpalm::ImuTask imu_task;
    imu_task.start(settings.preset);

    bool paused = false;
    bool dimmed = false;
    uint32_t last_chime_count = 0;
    uint32_t last_activity_ms = millis_now();

    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        M5.update();
        const uint32_t now_ms = millis_now();
        bool button_activity = false;

        // BtnA short press: Tare current orientation
        if (M5.BtnA.wasClicked()) {
            button_activity = true;
            imu_task.request_tare();
            audio.play_tare();
            ui.notify_tare(now_ms);
            ESP_LOGI(TAG, "Tare requested");
        }

        // BtnA long press (>= 700 ms): Pause / Resume monitoring
        if (M5.BtnA.wasHold()) {
            button_activity = true;
            paused = !paused;
            imu_task.set_paused(paused);
            audio.play_tare();
            ESP_LOGI(TAG, "Monitoring %s", paused ? "PAUSED" : "RESUMED");
        }

        // BtnB short press: Cycle sensitivity preset (Strict 8 -> Practice 15 -> Relaxed 25)
        if (M5.BtnB.wasClicked()) {
            button_activity = true;
            settings.preset = stillpalm::next_preset(settings.preset);
            imu_task.set_preset(settings.preset);
            store.save(settings);
            ESP_LOGI(TAG, "Preset -> %s (%.0f deg)",
                     stillpalm::preset_name(settings.preset),
                     stillpalm::preset_threshold_deg(settings.preset));
        }

        // BtnB long press (>= 700 ms): Cycle audio mode (Chime -> Soft -> Mute)
        if (M5.BtnB.wasHold()) {
            button_activity = true;
            settings.audio_mode = stillpalm::next_audio_mode(settings.audio_mode);
            audio.set_mode(settings.audio_mode);
            store.save(settings);
            if (settings.audio_mode != stillpalm::AudioMode::Mute) {
                audio.play_tare();
            }
            ESP_LOGI(TAG, "AudioMode -> %s", stillpalm::audio_mode_badge(settings.audio_mode));
        }

        if (M5.BtnA.isPressed() || M5.BtnB.isPressed()) {
            button_activity = true;
        }

        const stillpalm::LevelSnapshot snap = imu_task.get_snapshot();

        // Dispatch non-blocking audio chime & UI flash on new trigger event
        if (snap.chime_count != last_chime_count) {
            last_chime_count = snap.chime_count;
            audio.play_chime();
            ui.notify_chime(now_ms);
        }

        // Auto-dim backlight after 30 s while paused or completely stationary
        const bool active_motion = (!paused && snap.imu_ok && !snap.stationary);
        if (button_activity || active_motion) {
            last_activity_ms = now_ms;
            if (dimmed) {
                M5.Display.setBrightness(kBrightnessNormal);
                dimmed = false;
            }
        } else if (!dimmed && (now_ms - last_activity_ms) >= kAutoDimMs) {
            M5.Display.setBrightness(kBrightnessDim);
            dimmed = true;
        }

        ui.render(snap, settings.audio_mode, now_ms);

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kUiPeriodMs));
    }
}
