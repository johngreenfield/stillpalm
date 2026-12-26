#pragma once

#include "core/ahrs_filter.hpp"
#include "core/level_monitor.hpp"
#include "core/stillpalm_types.hpp"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>

namespace stillpalm {

// Dedicated 100 Hz FreeRTOS IMU sampling & AHRS task.
// Never blocks on display rendering or audio playback.
class ImuTask {
public:
    bool start(Preset initial_preset);

    void request_tare();
    void set_preset(Preset preset);
    void set_paused(bool paused);

    LevelSnapshot get_snapshot() const;

private:
    static void task_entry(void* arg);
    void run_loop();

    AhrsFilter ahrs_{};
    LevelMonitor monitor_{};

    mutable portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
    LevelSnapshot snapshot_{};

    std::atomic<bool> tare_requested_{false};
    std::atomic<uint8_t> desired_preset_{static_cast<uint8_t>(Preset::Practice)};
    std::atomic<bool> desired_paused_{false};

    TaskHandle_t task_handle_ = nullptr;
};

}  // namespace stillpalm
