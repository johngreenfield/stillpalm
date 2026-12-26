#pragma once

#include "core/stillpalm_types.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace stillpalm {

// Capability-aware non-blocking audio feedback HAL.
// - M5StickS3: pre-synthesized 16 kHz mono PCM Baoding bell chime + soft tare tink
//   with constant software volume cap (185/255 Chime, 110/255 Soft).
// - StickC family (piezo buzzer): resonant 2.4-3.6 kHz two-tone chime + tare chirp.
class AudioFeedback {
public:
    bool init(AudioMode initial_mode);

    void set_mode(AudioMode mode) { mode_ = mode; }
    AudioMode mode() const { return mode_; }

    // Non-blocking playback calls.
    void play_chime();
    void play_tare();

    bool is_pcm_bell() const { return use_pcm_bell_; }

private:
    void synthesize_bell_buffers();

    static constexpr uint32_t kSampleRate = 16000;
    static constexpr uint8_t kStickS3ChimeVol = 185;  // ~72% cap (brownout-safe on battery)
    static constexpr uint8_t kStickS3SoftVol = 110;   // ~43%
    static constexpr uint8_t kBuzzerChimeVol = 210;
    static constexpr uint8_t kBuzzerSoftVol = 110;

    AudioMode mode_ = AudioMode::Chime;
    bool enabled_ = false;
    bool use_pcm_bell_ = false;

    std::vector<int16_t> bell_pcm_;
    std::vector<int16_t> tare_pcm_;
};

}  // namespace stillpalm
