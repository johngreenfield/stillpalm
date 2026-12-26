#include "audio/audio_feedback.hpp"

#include <M5Unified.h>
#include <esp_log.h>

#include <algorithm>
#include <cmath>

namespace stillpalm {

namespace {
constexpr const char* TAG = "SP_AUDIO";
constexpr float kTwoPi = 2.0f * kPi;
}  // namespace

bool AudioFeedback::init(AudioMode initial_mode) {
    mode_ = initial_mode;
    enabled_ = M5.Speaker.isEnabled();

    if (!enabled_) {
        ESP_LOGW(TAG, "Speaker not enabled on this board");
        return false;
    }

    const m5::board_t board = M5.getBoard();
    // StickS3 has ES8311 I2S codec + AW8737 1W amp; StickC family uses passive piezo buzzer.
    use_pcm_bell_ = (board == m5::board_t::board_M5StickS3);

    if (use_pcm_bell_) {
        synthesize_bell_buffers();
        M5.Speaker.setVolume(kStickS3ChimeVol);
        ESP_LOGI(TAG, "Audio HAL: PCM Baoding bell (StickS3, cap=%u/255, bell=%u samples, tare=%u samples)",
                 kStickS3ChimeVol,
                 static_cast<unsigned>(bell_pcm_.size()),
                 static_cast<unsigned>(tare_pcm_.size()));
    } else {
        M5.Speaker.setVolume(kBuzzerChimeVol);
        ESP_LOGI(TAG, "Audio HAL: Piezo buzzer tones (board=%d)", static_cast<int>(board));
    }

    return true;
}

void AudioFeedback::synthesize_bell_buffers() {
    // 1. Warm Baoding-style bell chime: 0.80 s at 16 kHz (12,800 samples = 25.6 KB).
    // Additive bell partials with ~3 ms linear attack and staggered exponential decays.
    constexpr size_t kBellSamples = (kSampleRate * 80) / 100;  // 0.80 s
    constexpr size_t kAttackSamples = (kSampleRate * 3) / 1000;  // 3 ms
    constexpr size_t kFadeOutSamples = (kSampleRate * 15) / 1000;  // 15 ms

    struct Partial {
        float freq_hz;
        float amp;
        float tau_sec;
    };
    constexpr Partial kPartials[] = {
        { 880.0f, 0.44f, 0.28f},  // Fundamental (A5)
        {1760.0f, 0.24f, 0.19f},  // Octave
        {2425.0f, 0.16f, 0.12f},  // Bell minor-tenth/inharmonic shimmer
        {3512.0f, 0.09f, 0.07f},  // Upper metallic partial
        {4755.0f, 0.05f, 0.035f}, // Strike brightness
    };

    bell_pcm_.resize(kBellSamples);
    for (size_t i = 0; i < kBellSamples; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);

        float attack = 1.0f;
        if (i < kAttackSamples) {
            attack = static_cast<float>(i) / static_cast<float>(kAttackSamples);
        }

        float fade_out = 1.0f;
        const size_t rem = kBellSamples - 1 - i;
        if (rem < kFadeOutSamples) {
            fade_out = static_cast<float>(rem) / static_cast<float>(kFadeOutSamples);
        }

        float sample = 0.0f;
        for (const auto& p : kPartials) {
            sample += p.amp * std::exp(-t / p.tau_sec) * std::sin(kTwoPi * p.freq_hz * t);
        }

        sample *= attack * fade_out * 0.90f;
        sample = std::clamp(sample, -1.0f, 1.0f);
        bell_pcm_[i] = static_cast<int16_t>(sample * 32767.0f);
    }

    // 2. Soft tare confirmation tink: 0.10 s at 16 kHz (1,600 samples = 3.2 KB).
    constexpr size_t kTareSamples = kSampleRate / 10;  // 0.10 s
    constexpr size_t kTareAttack = (kSampleRate * 2) / 1000;
    constexpr size_t kTareFade = (kSampleRate * 10) / 1000;

    tare_pcm_.resize(kTareSamples);
    for (size_t i = 0; i < kTareSamples; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);

        float attack = (i < kTareAttack)
                           ? (static_cast<float>(i) / static_cast<float>(kTareAttack))
                           : 1.0f;
        const size_t rem = kTareSamples - 1 - i;
        float fade_out = (rem < kTareFade)
                             ? (static_cast<float>(rem) / static_cast<float>(kTareFade))
                             : 1.0f;

        float sample = 0.55f * std::exp(-t / 0.035f) * std::sin(kTwoPi * 1318.5f * t) +
                       0.25f * std::exp(-t / 0.020f) * std::sin(kTwoPi * 2637.0f * t);

        sample *= attack * fade_out * 0.75f;
        sample = std::clamp(sample, -1.0f, 1.0f);
        tare_pcm_[i] = static_cast<int16_t>(sample * 32767.0f);
    }
}

void AudioFeedback::play_chime() {
    if (!enabled_ || mode_ == AudioMode::Mute) {
        return;
    }

    if (use_pcm_bell_) {
        const uint8_t vol = (mode_ == AudioMode::Soft) ? kStickS3SoftVol : kStickS3ChimeVol;
        M5.Speaker.setVolume(vol);
        M5.Speaker.playRaw(bell_pcm_.data(), bell_pcm_.size(), kSampleRate, false, 1, 0, true);
    } else {
        const uint8_t vol = (mode_ == AudioMode::Soft) ? kBuzzerSoftVol : kBuzzerChimeVol;
        const uint32_t d1 = (mode_ == AudioMode::Soft) ? 50 : 70;
        const uint32_t d2 = (mode_ == AudioMode::Soft) ? 75 : 110;
        M5.Speaker.setVolume(vol);
        M5.Speaker.tone(2800.0f, d1, 0, true);
        M5.Speaker.tone(3520.0f, d2, 0, false);
    }
}

void AudioFeedback::play_tare() {
    if (!enabled_ || mode_ == AudioMode::Mute) {
        return;
    }

    if (use_pcm_bell_) {
        const uint8_t vol = (mode_ == AudioMode::Soft) ? kStickS3SoftVol : kStickS3ChimeVol;
        M5.Speaker.setVolume(vol);
        M5.Speaker.playRaw(tare_pcm_.data(), tare_pcm_.size(), kSampleRate, false, 1, 0, true);
    } else {
        const uint8_t vol = (mode_ == AudioMode::Soft) ? kBuzzerSoftVol : kBuzzerChimeVol;
        M5.Speaker.setVolume(vol);
        M5.Speaker.tone(3200.0f, 35, 0, true);
    }
}

}  // namespace stillpalm
