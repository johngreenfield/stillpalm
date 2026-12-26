#include "imu/imu_task.hpp"

#include <M5Unified.h>
#include <esp_log.h>
#include <esp_timer.h>

namespace stillpalm {

namespace {
constexpr const char* TAG = "SP_IMU";
constexpr uint32_t kPeriodMs = 10;  // 100 Hz
constexpr uint32_t kTaskStackBytes = 4096;
constexpr UBaseType_t kTaskPriority = 5;
constexpr uint32_t kBatteryPollTicks = 200;  // Every 2.0 s
}  // namespace

bool ImuTask::start(Preset initial_preset) {
    desired_preset_.store(static_cast<uint8_t>(initial_preset), std::memory_order_relaxed);
    desired_paused_.store(false, std::memory_order_relaxed);
    monitor_.set_preset(initial_preset);

    {
        portENTER_CRITICAL(&mux_);
        snapshot_.preset = initial_preset;
        snapshot_.threshold_deg = preset_threshold_deg(initial_preset);
        snapshot_.imu_ok = M5.Imu.isEnabled();
        snapshot_.battery_pct = M5.Power.getBatteryLevel();
        portEXIT_CRITICAL(&mux_);
    }

    const BaseType_t ok = xTaskCreate(
        &ImuTask::task_entry,
        "sp_imu",
        kTaskStackBytes,
        this,
        kTaskPriority,
        &task_handle_);

    if (ok != pdPASS) {
        ESP_LOGE(TAG, "Failed to create sp_imu task");
        return false;
    }

    ESP_LOGI(TAG, "Started sp_imu task at 100 Hz (imu_enabled=%d)",
             M5.Imu.isEnabled() ? 1 : 0);
    return true;
}

void ImuTask::request_tare() {
    tare_requested_.store(true, std::memory_order_release);
}

void ImuTask::set_preset(Preset preset) {
    desired_preset_.store(static_cast<uint8_t>(preset), std::memory_order_release);
}

void ImuTask::set_paused(bool paused) {
    desired_paused_.store(paused, std::memory_order_release);
}

LevelSnapshot ImuTask::get_snapshot() const {
    LevelSnapshot copy{};
    portENTER_CRITICAL(&mux_);
    copy = snapshot_;
    portEXIT_CRITICAL(&mux_);
    return copy;
}

void ImuTask::task_entry(void* arg) {
    static_cast<ImuTask*>(arg)->run_loop();
}

void ImuTask::run_loop() {
    const bool imu_enabled = M5.Imu.isEnabled();
    TickType_t last_wake = xTaskGetTickCount();
    int64_t prev_us = esp_timer_get_time();

    int32_t cached_bat = M5.Power.getBatteryLevel();
    uint32_t tick_count = 0;

    while (true) {
        // Apply pending preset / pause updates from UI task.
        const Preset p = static_cast<Preset>(desired_preset_.load(std::memory_order_acquire));
        if (p != monitor_.preset()) {
            monitor_.set_preset(p);
        }
        const bool paused = desired_paused_.load(std::memory_order_acquire);
        if (paused != monitor_.is_paused()) {
            monitor_.set_paused(paused);
        }

        const int64_t now_us = esp_timer_get_time();
        const float dt_sec = static_cast<float>(now_us - prev_us) * 1e-6f;
        prev_us = now_us;
        const uint32_t now_ms = static_cast<uint32_t>(now_us / 1000);

        if (imu_enabled) {
            M5.Imu.update();
            m5::IMU_Class::imu_data_t raw{};
            M5.Imu.getImuData(&raw);

            const Vec3 accel{raw.accel.x, raw.accel.y, raw.accel.z};
            const Vec3 gyro{raw.gyro.x, raw.gyro.y, raw.gyro.z};

            const bool was_init = ahrs_.is_initialized();
            ahrs_.update(accel, gyro, dt_sec);

            // Auto-tare on the very first valid gravity-aligned sample.
            if (!was_init && ahrs_.is_initialized()) {
                monitor_.tare(ahrs_.gravity_body());
                ESP_LOGI(TAG, "AHRS initialized and auto-tared");
            }

            if (tare_requested_.exchange(false, std::memory_order_acq_rel) && ahrs_.is_initialized()) {
                monitor_.tare(ahrs_.gravity_body());
            }

            auto res = monitor_.update(ahrs_.gravity_body(), now_ms, true, ahrs_.is_stationary());
            res.snapshot.battery_pct = cached_bat;

            portENTER_CRITICAL(&mux_);
            snapshot_ = res.snapshot;
            portEXIT_CRITICAL(&mux_);
        } else {
            auto res = monitor_.update(Vec3{0.0f, 0.0f, 1.0f}, now_ms, false, true);
            res.snapshot.battery_pct = cached_bat;

            portENTER_CRITICAL(&mux_);
            snapshot_ = res.snapshot;
            portEXIT_CRITICAL(&mux_);
        }

        // Poll battery on this same task to avoid concurrent I2C access with IMU.
        ++tick_count;
        if ((tick_count % kBatteryPollTicks) == 0) {
            cached_bat = M5.Power.getBatteryLevel();
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kPeriodMs));
    }
}

}  // namespace stillpalm
