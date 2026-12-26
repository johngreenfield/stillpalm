#include "settings.hpp"

#include <esp_log.h>
#include <nvs.h>
#include <nvs_flash.h>

namespace stillpalm {

namespace {
constexpr const char* TAG = "SP_NVS";
constexpr const char* kNamespace = "stillpalm";
constexpr const char* kKeyPreset = "preset";
constexpr const char* kKeyAudio = "audio";
constexpr const char* kKeyIndicator = "ind_mode";
}  // namespace

bool SettingsStore::init() {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition needs erase (%s); erasing...", esp_err_to_name(err));
        err = nvs_flash_erase();
        if (err == ESP_OK) {
            err = nvs_flash_init();
        }
    }

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "NVS unavailable (%s); running with defaults", esp_err_to_name(err));
        ready_ = false;
        return false;
    }

    ready_ = true;
    ESP_LOGI(TAG, "NVS initialized (namespace='%s')", kNamespace);
    return true;
}

AppSettings SettingsStore::load() const {
    AppSettings out{};
    if (!ready_) {
        return out;
    }

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kNamespace, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        if (err != ESP_ERR_NVS_NOT_FOUND) {
            ESP_LOGW(TAG, "nvs_open(READONLY) failed: %s", esp_err_to_name(err));
        }
        return out;
    }

    uint8_t raw = 0;
    if (nvs_get_u8(handle, kKeyPreset, &raw) == ESP_OK && is_valid_preset(raw)) {
        out.preset = static_cast<Preset>(raw);
    }
    if (nvs_get_u8(handle, kKeyAudio, &raw) == ESP_OK && is_valid_audio_mode(raw)) {
        out.audio_mode = static_cast<AudioMode>(raw);
    }
    if (nvs_get_u8(handle, kKeyIndicator, &raw) == ESP_OK && is_valid_indicator_mode(raw)) {
        out.indicator_mode = static_cast<IndicatorMode>(raw);
    }

    nvs_close(handle);
    ESP_LOGI(TAG, "Loaded settings: preset=%s, audio=%s, indicator=%s",
             preset_name(out.preset),
             audio_mode_badge(out.audio_mode),
             indicator_mode_label(out.indicator_mode));
    return out;
}

bool SettingsStore::save(const AppSettings& settings) const {
    if (!ready_) {
        return false;
    }

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kNamespace, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs_open(READWRITE) failed: %s", esp_err_to_name(err));
        return false;
    }

    err = nvs_set_u8(handle, kKeyPreset, static_cast<uint8_t>(settings.preset));
    if (err == ESP_OK) {
        err = nvs_set_u8(handle, kKeyAudio, static_cast<uint8_t>(settings.audio_mode));
    }
    if (err == ESP_OK) {
        err = nvs_set_u8(handle, kKeyIndicator, static_cast<uint8_t>(settings.indicator_mode));
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }

    nvs_close(handle);

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to save settings: %s", esp_err_to_name(err));
        return false;
    }
    return true;
}

}  // namespace stillpalm
