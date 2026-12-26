#pragma once

#include "stillpalm_types.hpp"

#include <cstdint>

namespace stillpalm {

// Pure C++20 button press/hold/release tracker that consumes the release
// following a long press so releasing a held button never triggers a short action.
class ButtonTracker {
public:
    enum class Event : uint8_t {
        None = 0,
        ShortRelease = 1,
        LongPress = 2,
    };

    explicit constexpr ButtonTracker(uint32_t hold_thresh_ms = 700)
        : hold_thresh_ms_(hold_thresh_ms) {}

    Event update(bool is_down, uint32_t now_ms) {
        Event ev = Event::None;
        if (is_down && !was_down_) {
            down_since_ms_ = now_ms;
            hold_fired_ = false;
        } else if (is_down && was_down_) {
            if (!hold_fired_ && (now_ms - down_since_ms_) >= hold_thresh_ms_) {
                hold_fired_ = true;
                ev = Event::LongPress;
            }
        } else if (!is_down && was_down_) {
            if (!hold_fired_) {
                ev = Event::ShortRelease;
            }
            hold_fired_ = false;
        }
        was_down_ = is_down;
        return ev;
    }

    bool is_down() const { return was_down_; }

private:
    uint32_t hold_thresh_ms_;
    bool was_down_ = false;
    uint32_t down_since_ms_ = 0;
    bool hold_fired_ = false;
};

enum class BannerNotice : uint8_t {
    None = 0,
    Tared = 1,
    Ball = 2,
    Bubble = 3,
};

struct ControllerActions {
    bool request_tare = false;
    bool play_tare_tink = false;
    bool settings_changed = false;
    bool mode_changed = false;
    bool any_button_activity = false;
    BannerNotice banner = BannerNotice::None;
};

// Pure C++20 3-state app mode & button controller (Active / Paused / TareMode).
class AppController {
public:
    explicit constexpr AppController(Preset preset = Preset::Practice,
                                     AudioMode audio_mode = AudioMode::Chime,
                                     IndicatorMode indicator_mode = IndicatorMode::RollingBall,
                                     uint32_t hold_thresh_ms = 700)
        : btn_a_(hold_thresh_ms),
          btn_b_(hold_thresh_ms),
          preset_(preset),
          audio_mode_(audio_mode),
          indicator_mode_(indicator_mode) {}

    ControllerActions update(bool btn_a_down, bool btn_b_down, uint32_t now_ms) {
        ControllerActions act{};

        const bool a_was = btn_a_.is_down();
        const bool b_was = btn_b_.is_down();
        const auto ev_a = btn_a_.update(btn_a_down, now_ms);
        const auto ev_b = btn_b_.update(btn_b_down, now_ms);

        if (btn_a_down || btn_b_down || a_was != btn_a_down || b_was != btn_b_down) {
            act.any_button_activity = true;
        }

        if (mode_ == AppMode::TareMode) {
            if (ev_a == ButtonTracker::Event::ShortRelease) {
                act.request_tare = true;
                act.play_tare_tink = true;
                act.banner = BannerNotice::Tared;
            } else if (ev_a == ButtonTracker::Event::LongPress) {
                mode_ = prior_mode_;
                act.mode_changed = true;
                act.play_tare_tink = true;
            }

            if (ev_b == ButtonTracker::Event::ShortRelease) {
                indicator_mode_ = next_indicator_mode(indicator_mode_);
                act.settings_changed = true;
                act.banner = (indicator_mode_ == IndicatorMode::RollingBall)
                                 ? BannerNotice::Ball
                                 : BannerNotice::Bubble;
            } else if (ev_b == ButtonTracker::Event::LongPress) {
                audio_mode_ = next_audio_mode(audio_mode_);
                act.settings_changed = true;
                if (audio_mode_ != AudioMode::Mute) {
                    act.play_tare_tink = true;
                }
            }
        } else {
            // Normal mode: Active or Paused
            if (ev_a == ButtonTracker::Event::ShortRelease) {
                mode_ = (mode_ == AppMode::Active) ? AppMode::Paused : AppMode::Active;
                act.mode_changed = true;
            } else if (ev_a == ButtonTracker::Event::LongPress) {
                prior_mode_ = mode_;
                mode_ = AppMode::TareMode;
                act.mode_changed = true;
                act.play_tare_tink = true;
            }

            if (ev_b == ButtonTracker::Event::ShortRelease) {
                preset_ = next_preset(preset_);
                act.settings_changed = true;
            } else if (ev_b == ButtonTracker::Event::LongPress) {
                audio_mode_ = next_audio_mode(audio_mode_);
                act.settings_changed = true;
                if (audio_mode_ != AudioMode::Mute) {
                    act.play_tare_tink = true;
                }
            }
        }

        return act;
    }

    AppMode mode() const { return mode_; }
    bool chimes_suppressed() const { return mode_ != AppMode::Active; }
    Preset preset() const { return preset_; }
    AudioMode audio_mode() const { return audio_mode_; }
    IndicatorMode indicator_mode() const { return indicator_mode_; }

private:
    ButtonTracker btn_a_;
    ButtonTracker btn_b_;
    AppMode mode_ = AppMode::Active;
    AppMode prior_mode_ = AppMode::Active;
    Preset preset_;
    AudioMode audio_mode_;
    IndicatorMode indicator_mode_;
};

}  // namespace stillpalm
