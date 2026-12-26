#pragma once

#include "core/stillpalm_types.hpp"

#include <M5Unified.h>

#include <cstdint>

namespace stillpalm {

// Flicker-free 135x240 spirit-level UI rendered via an offscreen 16-bit M5Canvas.
class LevelUI {
public:
    bool init();

    void notify_tare(uint32_t now_ms);
    void notify_chime(uint32_t now_ms);

    void render(const LevelSnapshot& snap, AudioMode audio_mode, uint32_t now_ms);

private:
    M5Canvas canvas_{&M5.Display};
    int32_t width_ = 135;
    int32_t height_ = 240;
    bool sprite_ok_ = false;

    uint32_t tare_flash_until_ms_ = 0;
    uint32_t tare_banner_until_ms_ = 0;
    uint32_t chime_flash_until_ms_ = 0;

    // Smoothed bubble position in normalized reticle coordinates [-1, 1]
    float bubble_nx_ = 0.0f;
    float bubble_ny_ = 0.0f;
};

}  // namespace stillpalm
