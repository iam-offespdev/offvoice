# OffVoice v1.0.0 — 100% Offline ESP32-S3 Voice Assistant & ESP-NOW Smart Home

No cloud. No subscription. No coding required.

OffVoice turns an **ESP32-S3 (16 MB Flash, 8 MB PSRAM)** + **INMP441** mic into a private offline voice hub (`"Alexa"` wake word, up to **80 commands**, **16-D Voiceprint Lock**, **17 WLED effects + music sync**) that controls multi-room **ESP-NOW** nodes (**ESP32-C3**, **ESP32**, **ESP32-S3**, **ESP8266**) and **Official WLED** lights.

## Highlights

- **Offline Voice Engine:** WakeNet9 (`wn9_alexa`) + MultiNet7 (`mn7_en`), DC-blocker filter, real-time mic diagnostics.
- **Voiceprint Lock:** On-device 16-D speaker verification (`5/5` enroll, adaptive learning, lock toggle).
- **Multi-Output Feedback:** WS2812 RGB + single GPIO LED + 3 dedicated Wake/Listen/OK LEDs + buzzer chimes + Night Mode.
- **Multi-Room ESP-NOW Ecosystem:**
  - Selectable `0–8` outputs, 4 board types (**ESP32-S3 / ESP32 / ESP32-C3 / ESP8266**).
  - Node roles: `relay`, `sensor` (live `temp`, `hum`, `pir`, `lux`, `bat`, `sens`), `remote`, `multi`.
  - Standalone **WLED / ESP-NOW Code Generator** (`web/espnow-generator.html`) for Official WLED 13-byte WiZmote remotes, Dual Bridges, and `remote.json`.
  - Unified **Kconfig ESP32-C3 node firmware** (`defaults_node1.conf` / `defaults_node2.conf`).
- **Security & Reliability Fixes:** Hub MAC allowlist + required `"op"`, bounded HTTP body reads (max 3 timeouts), optional `X-OffVoice-Token` PIN auth, restricted CORS, masked Wi-Fi passwords (`"********"`), and automatic `1–13` channel discovery (`ch_req`/`ch_ack`).
- **4 High-Contrast Themes:** `Light` (high-contrast white), `White`, `IBM`, and `Green` across Web Studio, Generator, and Android (`WHT`/`GRN`/`AMB`/`ICE`).

## Release Assets to Attach

| Asset | File Path in Repo | Notes |
| --- | --- | --- |
| Hub Merged Binary | `web/firmware/esp-voice-studio-merged.bin` | First-time flash at `0x0` (6.4 MB) |
| Hub App Only | `web/firmware/esp_voice_studio.bin` | App update at `0x20000` (2.1 MB, preserves NVS) |
| Node #1 Binary | `firmware_node_c3/node1_room1_relay.bin` | ESP32-C3 2-CH Active-LOW relay (G21/G20, 768 KB) |
| Node #2 Binary | `firmware_node_c3/node2_room2_onboard_led.bin` | ESP32-C3 onboard LED (G8, 768 KB) |
| Android APK | `web/downloads/OffVoice-v1.0.apk` | Signed un-minified release APK (14 MB, no R8) |
| Overview Deck | `OffVoice_Concept_Overview.pdf` | 7-slide architecture & concept PDF (1.7 MB) |

## Quick Flash

Use the live Web Flasher (Chrome / Edge):
- **GitHub Pages:** `https://iam-offespdev.github.io/offvoice/`
- **WLED / ESP-NOW Generator:** `https://iam-offespdev.github.io/offvoice/espnow-generator.html`

> **Tip:** To update an existing Hub without wiping NVS, flash only `esp_voice_studio.bin` at offset `0x20000`.
