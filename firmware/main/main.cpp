#include "audio/audio_feedback.hpp"
#include "core/app_controller.hpp"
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

const char* app_mode_to_string(stillpalm::AppMode m) {
    switch (m) {
        case stillpalm::AppMode::Active:   return "ACTIVE";
        case stillpalm::AppMode::Paused:   return "PAUSED";
        case stillpalm::AppMode::TareMode: return "TARE_MODE";
        default:                           return "ACTIVE";
    }
}

}  // namespace

extern "C" void app_main(void) {
    auto cfg = M5.config();
    cfg.internal_imu = true;
    cfg.internal_spk = true;
    M5.begin(cfg);

    M5.Display.setBrightness(kBrightnessNormal);

    ESP_LOGI(TAG, "StillPalm v0.1.1 boot (board=%s id=%d, %ldx%ld)",
             board_to_string(M5.getBoard()),
             static_cast<int>(M5.getBoard()),
             static_cast<long>(M5.Display.width()),
             static_cast<long>(M5.Display.height()));

    stillpalm::SettingsStore store;
    store.init();
    stillpalm::AppSettings settings = store.load();

    stillpalm::AppController controller(
        settings.preset,
        settings.audio_mode,
        settings.indicator_mode,
        kHoldThreshMs);

    stillpalm::AudioFeedback audio;
    audio.init(controller.audio_mode());

    stillpalm::LevelUI ui;
    ui.init();

    stillpalm::ImuTask imu_task;
    imu_task.start(controller.preset());

    bool dimmed = false;
    uint32_t last_chime_count = 0;
    uint32_t last_activity_ms = millis_now();

    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        M5.update();
        const uint32_t now_ms = millis_now();

        const auto actions = controller.update(
            M5.BtnA.isPressed(),
            M5.BtnB.isPressed(),
            now_ms);

        if (actions.request_tare) {
            imu_task.request_tare();
            ESP_LOGI(TAG, "Tare executed");
        }

        if (actions.mode_changed) {
            imu_task.set_paused(controller.chimes_suppressed());
            ESP_LOGI(TAG, "AppMode -> %s", app_mode_to_string(controller.mode()));
        }

        if (actions.settings_changed) {
            settings.preset = controller.preset();
            settings.audio_mode = controller.audio_mode();
            settings.indicator_mode = controller.indicator_mode();
            imu_task.set_preset(settings.preset);
            audio.set_mode(settings.audio_mode);
            store.save(settings);
            ESP_LOGI(TAG, "Settings -> preset=%s, audio=%s, indicator=%s",
                     stillpalm::preset_name(settings.preset),
                     stillpalm::audio_mode_badge(settings.audio_mode),
                     stillpalm::indicator_mode_label(settings.indicator_mode));
        }

        if (actions.play_tare_tink) {
            audio.play_tare();
        }

        if (actions.banner != stillpalm::BannerNotice::None) {
            ui.notify_banner(actions.banner, now_ms);
        }

        const stillpalm::LevelSnapshot snap = imu_task.get_snapshot();

        // Dispatch non-blocking audio chime & UI flash on new trigger event (Active mode only)
        if (snap.chime_count != last_chime_count) {
            last_chime_count = snap.chime_count;
            if (!controller.chimes_suppressed()) {
                audio.play_chime();
                ui.notify_chime(now_ms);
            }
        }

        // Auto-dim backlight after 30 s while paused or completely stationary;
        // reset immediately on any button activity, mode change, or active movement.
        const bool active_motion = (controller.mode() != stillpalm::AppMode::Paused &&
                                    snap.imu_ok && !snap.stationary);
        if (actions.any_button_activity || actions.mode_changed || active_motion) {
            last_activity_ms = now_ms;
            if (dimmed) {
                M5.Display.setBrightness(kBrightnessNormal);
                dimmed = false;
            }
        } else if (!dimmed && (now_ms - last_activity_ms) >= kAutoDimMs) {
            M5.Display.setBrightness(kBrightnessDim);
            dimmed = true;
        }

        ui.render(snap,
                  controller.mode(),
                  controller.indicator_mode(),
                  controller.audio_mode(),
                  now_ms);

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kUiPeriodMs));
    }
}
