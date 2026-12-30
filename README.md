# StillPalm

**StillPalm** is an open-source digital palm and wrist level for the **M5Stack Stick** series, inspired by traditional Baoding balls for Tai Chi, Qi Gong, and steady-hand or balance practice.

Hold a Stick in your palm or strap it to your wrist, tare your starting posture, and move freely—when your hand tilts beyond your chosen threshold, StillPalm gives gentle, immediate audio and visual feedback (a warm synthesized Baoding bell on M5StickS3, or a crisp two-tone piezo chime on StickC boards).

---

## Key Features

* **100 Hz 6-DOF Mahony AHRS with Linear-Acceleration Rejection:** Smooth horizontal arm sweeps and lateral hand movements do not cause false tilt spikes or unwanted chimes.
* **Yaw-Invariant Arbitrary-Angle Tare:** Tare flat on your palm, tilted on your wrist, or in any starting posture. Rotating horizontally (yaw) produces zero tilt drift.
* **Two Reticle Indicator Modes:**
  * **Rolling Ball (default):** Solid ball with specular highlight that rolls toward the *low (dipped)* edge of your palm like a weighted Baoding ball.
  * **Spirit Level:** Outlined air bubble that floats toward the *high* edge like a traditional spirit level.
* **Hysteresis & Cooldown Chime Logic:** Visual warning at 70% of threshold, chime at threshold, hysteresis re-arming, and a 600 ms cooldown prevent chime spam while holding a tilt.
* **Flicker-Free 30 Hz UI & Auto-Dim:** Offscreen 16-bit `M5Canvas` sprite rendering with automatic backlight dimming after 30 s of stillness or pause.
* **Persistent Settings:** Sensitivity preset, audio mode, and indicator mode are saved automatically in standard NVS (`"stillpalm"` namespace).
* **M5Launcher-Ready:** Partition-agnostic at runtime with lean app binaries (< 500 KiB).

---

## Supported Hardware

| Target | SoC | Boards | IMU | Audio Output |
| :--- | :--- | :--- | :--- | :--- |
| `sticks3` | `esp32s3` | M5StickS3 | BMI270 | Pre-synthesized 16 kHz Baoding bell chime on ES8311 I2S speaker (battery-safe software volume cap) |
| `stickc` | `esp32` | M5StickC Plus2, StickC Plus, StickC | MPU6886 / SH200Q | Resonant two-tone piezo buzzer chime (2.8 kHz / 3.52 kHz) |

---

## Controls (`v0.1.1`)

### Normal Mode (`Active` / `Paused`)

| Button | Action | Behavior |
| :--- | :--- | :--- |
| **BtnA** | Short press (< 700 ms) | Toggle `Active` ↔ `Paused` (chimes suppressed while paused) |
| **BtnA** | Hold (≥ 700 ms) | Enter **Tare Mode** (remembers whether you came from `Active` or `Paused`) |
| **BtnB** | Short press (< 700 ms) | Cycle sensitivity preset: `Strict 8°` → `Practice 15°` → `Relaxed 25°` (saved to NVS) |
| **BtnB** | Hold (≥ 700 ms) | Cycle audio mode: `BELL` → `SOFT` → `MUTE` (saved to NVS) |

### Tare Mode (Cyan Ring, Live Reticle, Chimes Suppressed)

| Button | Action | Behavior |
| :--- | :--- | :--- |
| **BtnA** | Short press (< 700 ms) | Tare / zero current orientation (`TARED` confirmation + soft tink) |
| **BtnA** | Hold (≥ 700 ms) | Exit **Tare Mode** back to prior `Active` or `Paused` state |
| **BtnB** | Short press (< 700 ms) | Toggle indicator mode: `Rolling Ball` (`BALL`) ↔ `Spirit Level` (`BUBBLE`) (saved to NVS) |
| **BtnB** | Hold (≥ 700 ms) | Cycle audio mode: `BELL` → `SOFT` → `MUTE` (saved to NVS) |

---

## Installation

Prebuilt release packages include two binaries per target (`sticks3` and `stickc`) plus `SHA256SUMS.txt`:

* **M5Launcher (Recommended):**
  Upload `stillpalm-<version>-<target>-app.bin` to your device via the M5Launcher WebUI or SD card and launch it directly. StillPalm does not require custom partitions.
* **Standalone Flash / M5Burner:**
  Flash `stillpalm-<version>-<target>-merged.bin` at offset `0x0` using M5Burner or `esptool`:
  ```powershell
  # Example for M5StickS3 (replace COMx with your port)
  esptool --chip esp32s3 --port COMx write-flash 0x0 stillpalm-v0.1.1-sticks3-merged.bin

  # Example for M5StickC / Plus / Plus2
  esptool --chip esp32 --port COMx write-flash 0x0 stillpalm-v0.1.1-stickc-merged.bin
  ```

---

## Building from Source & Testing

StillPalm is a pure **ESP-IDF v6.1.1** C++20 project (no Arduino component) using `m5stack/m5unified` and `m5stack/m5gfx`.

### Prerequisites (Windows)
* [ESP-IDF v6.1.1](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32/get-started/windows-setup.html) installed via the Espressif Online Installer
* PowerShell (Windows PowerShell 5.1+)
* Visual Studio Build Tools (`cl.exe`) or `g++` for running host-side C++20 unit tests

### Commands

```powershell
# Run host-side C++20 core math & state-machine unit tests
.\scripts\test_host.ps1

# Build firmware for both targets (sticks3 and stickc) in isolated build dirs
.\scripts\build.ps1 -Target all

# Package M5Launcher app .bin, merged .bin, and SHA256SUMS.txt
.\scripts\package_release.ps1 -Version v0.1.1 -Target all
```

---

## Roadmap

* **v0.1 (Done):** Standalone 100 Hz AHRS digital level, Rolling Ball & Spirit Level indicator modes, dedicated Tare Mode, synthesized Baoding bell (StickS3) & piezo chime (StickC), NVS persistence, and M5Launcher packaging.
* **v0.2 (Planned):** On-device practice session logging and post-session summary (`% time level`, chime count, max tilt, longest steady streak) with partition-agnostic storage.
* **v0.3 (Planned):** Dual-hand synchronization over ESP-NOW (paired StickS3 + StickC with synchronized countdown tare and optional cross-device audio relay).
* **v0.4 (Planned):** Flutter Android companion app over NimBLE GATT for session history, 2D polar tilt heatmaps, left/right symmetry charts, and custom tuning.

---

## License

StillPalm is released under the [MIT License](LICENSE).
