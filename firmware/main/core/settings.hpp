#pragma once

#include "stillpalm_types.hpp"

namespace stillpalm {

struct AppSettings {
    Preset preset = Preset::Practice;
    AudioMode audio_mode = AudioMode::Chime;
    IndicatorMode indicator_mode = IndicatorMode::RollingBall;
};

class SettingsStore {
public:
    // Initialize NVS gracefully (partition-agnostic for M5Launcher).
    // Returns true if NVS is available for persistence.
    bool init();

    // Load settings from NVS, falling back to defaults if absent or unavailable.
    AppSettings load() const;

    // Persist settings to NVS. Safe no-op if NVS is unavailable.
    bool save(const AppSettings& settings) const;

private:
    bool ready_ = false;
};

}  // namespace stillpalm
