# OffVoice — Agent Handoff Summary

> Read this file first if you are a new AI agent continuing work on **OffVoice**.

- **Repository:** `/home/abhishek/OffVoice`
- **Remote:** `https://github.com/iam-offespdev/offvoice` (`main` branch)
- **Last Verified Commit:** `81383b1` (`README.md` overhaul after `dbbbb76` release push — clean & synced)
- **Prior Conversation ID:** `78ca461d-ea6f-4a3e-8f79-a263f03a9766`
- **Transcript:** `/home/abhishek/.gemini/antigravity-cli/brain/78ca461d-ea6f-4a3e-8f79-a263f03a9766/.system_generated/logs/transcript.jsonl`
- **Overview PDF:** `/home/abhishek/OffVoice/OffVoice_Concept_Overview.pdf` (7 widescreen slides, updated to `dbbbb76`/`81383b1`)
- **ESP-IDF Environment:** `/home/abhishek/esp-idf-v5.3.1` (ESP-IDF v5.3.1)

---

## 1. What OffVoice Is

100% offline **ESP32-S3** voice assistant + multi-room **ESP-NOW** smart-home ecosystem:
- **Hub (ESP32-S3):** Wake word (`Alexa` only, `DET_MODE_90`), up to **80** offline voice commands, offline Speaker Verification / Voiceprint Lock (`16-D`, `vs_spk`), multi-output status feedback (WS2812 + single GPIO LED + 3 dedicated Wake/Listen/OK LEDs + buzzer chimes + Night mode), **17 WLED effects + music sync**, hardened HTTP API (`X-OffVoice-Token` optional PIN, restricted CORS, max-3 timeout retry cap, masked `ap_pass`/`sta_pass`/`api_pin`), built-in Wi-Fi UI (`firmware/main/web_ui_html.h`).
- **Nodes (`firmware_node_c3/`):** Unified ESP-IDF v5.3.1 Kconfig node firmware (`main/Kconfig.projbuild`, `defaults_node1.conf`, `defaults_node2.conf`) supporting `0–4` outputs, Hub MAC allowlist, strict `"op"` validation, automatic **1–13 channel discovery** (`ch_req`/`ch_ack`), broadcast heartbeats, and `8.5 dBm` (`34`) TX cap.
- **Node Roles & Boards:** Hub + Web Studio + Android support **`esp32s3`**, **`esp32`**, **`esp32c3`**, and **`esp8266`** boards; roles **`relay`**, **`sensor`** (`0` relays allowed; live `temp`, `hum`, `pir`, `lux`, `bat`, `sens` telemetry), **`remote`** (`0` relays allowed), and **`multi`**.
- **Web Studio / Flasher (`web/`):** `index.html`, `src/app.js`, `src/styles.css` (`?v=20261224d`), plus standalone **`web/espnow-generator.html`** (Official WLED 13-byte WiZmote remote / Dual Bridge / `0–8` device OffVoice node + `remote.json`). **4 themes:** `Light` (high-contrast white), `White` (White Phosphor), `IBM` (Classic Amber), and `Green` (CRT Green, default).
- **Android Companion App:** Prebuilt full un-minified signed release APK at `web/downloads/OffVoice-v1.0.apk` (`13,898,246` bytes / ~14 MB, 3 merged DEX files, **no R8**) + QR code `web/downloads/offvoice-apk-qr.png`. Supports `GREEN`, `AMBER`, `ICE`, and high-contrast **`LIGHT` (`WHT`)** themes + `WifiTransport.apiToken` (`X-OffVoice-Token`).

---

## 2. Live Hardware Inventory

| Device | Chip | MAC / Address | Hardware & Notes |
| --- | --- | --- | --- |
| **Hub** | ESP32-S3 | STA: `68:9D:D2:C3:48:C8`<br>SoftAP: `68:9D:D2:C3:48:C9` | SoftAP-only mode (`VoiceStudio-48C9` / `voicestudio`, Channel `1`). **Flashed app (`0x20000`) at `04:48` (pre-Fixes #2–#5!)** — latest `web/firmware/esp_voice_studio.bin` (`2,100,544` B, **includes Fixes #2–#4 + ESP8266 + Node Roles/Sensors**) is built & exported, NOT flashed yet. NVS holds **14 active voice commands** (commands 19–22 target `node_id: 1`; none mapped to `node_id: 2` yet), `wake_mode=0`, `gain_pct=315`, `listen_timeout_ms=8210`, `fb.gpio_en=true`, `fb.gpio_pin=7`, `SPK_ID enrolled=1 (5/5) mode=2 auto=1 lock=0 adapts=10`. |
| **Node #1 (`Room 1`)** | ESP32-C3 Mini | `90:DA:72:87:43:78` | 2-CH Active-LOW blue relay (`GPIO 21` = Fan [bit 0], `GPIO 20` = Light [bit 1]). Requires `esp_wifi_set_max_tx_power(34)` (**8.5 dBm**) + Broadcast heartbeat (`FF:FF:FF:FF:FF:FF`). |
| **Node #2 (`Room 2`)** | ESP32-C3 Mini | `AC:27:6E:F4:E5:E4` | Onboard blue LED (`GPIO 8`, Active-LOW, 2 quick boot blinks) + Broadcast heartbeat (`FF:FF:FF:FF:FF:FF`). |

---

## 3. Key Paths & Artifacts

- **Hub Firmware Bins (`web/firmware/`):**
  - `esp_voice_studio.bin` (`2,100,544` bytes, ~2.1 MB, `33%` app partition free)
  - `esp-voice-studio-merged.bin` (`6.4 MB` / `0x64f79b` bytes)
  - `bootloader.bin` (`22K`), `partition-table.bin` (`3.0K`), `srmodels.bin` (`3.2M`), `manifest.json`
- **ESP32-C3 Node Firmware (`firmware_node_c3/`):**
  - `main/Kconfig.projbuild` + unified `main/main.c` (`defaults_node1.conf`, `defaults_node2.conf`)
  - Latest build: `build/offvoice_node_c3.bin` (`0xc5110` bytes, `23%` free — **not flashed yet**)
  - Earlier verified bins: `node1_room1_relay.bin` (`768K`), `node2_room2_onboard_led.bin` (`768K`)
- **Web Studio & Generator:** `web/index.html`, `web/src/app.js`, `web/src/styles.css` (`?v=20261224d`), `web/espnow-generator.html`
- **Android APK:** `web/downloads/OffVoice-v1.0.apk` (`13,898,246` bytes, ~14 MB, un-minified release, `48.95 MB` uncompressed / 3 DEX files)
- **Docs:** `README.md` (overhauled & pushed at `81383b1`), `OffVoice_Concept_Overview.pdf`

---

## 4. Security Fixes Completed (`dbbbb76`)

1. **FIX #1:** Node `on_espnow_recv()` enforces trusted Hub STA/AP MAC allowlist and requires explicit string `"op"` (no default `"on"`).
2. **FIX #2:** `read_req_body_alloc()` in `web_server.c` caps consecutive `HTTPD_SOCK_ERR_TIMEOUT` retries at `3`.
3. **FIX #3:** `web_server.c` drops wildcard CORS `*` (allows `http://192.168.4.1`, `127.0.0.1`, `localhost`) and enforces optional constant-time `X-OffVoice-Token` auth (`api_pin` in NVS, disabled while empty). `GET /api/config` masks `ap_pass`/`sta_pass`/`api_pin` as `"********"` (never overwritten on save). `web_ui_html.h` prompts on `401`; `WifiTransport.kt` supports `apiToken`.
4. **FIX #4:** Node auto-discovers Hub Wi-Fi channel (`1..13`) via `ch_req` / `ch_ack` broadcast (`peer.channel = 0`).
5. **FIX #5:** Unified `firmware_node_c3/main/main.c` driven by `Kconfig.projbuild` (`defaults_node1.conf` / `defaults_node2.conf`).

---

## 5. Critical Gotchas & Rules

- **Do NOT wipe Hub NVS** — always flash **only `0x20000`** (`esp_voice_studio.bin`) when updating Hub.
- **Keep Android APK un-minified** (no R8). Release APK is **~14 MB** (3 merged DEX files), vs old Debug APK ~20.5 MB (11 split DEX files).
- **Build Android offline if network hangs:** `ANDROID_HOME=/home/abhishek/Android/Sdk ./gradlew assembleRelease --no-daemon --offline --no-configuration-cache -x lintVitalRelease -x lintVitalAnalyzeRelease`.
- **Unicast vs Broadcast heartbeats:** Always broadcast (`FF:FF:FF:FF:FF:FF`) so SoftAP-only Hub (`:C9`) receives them.
- **ESP32-C3 SuperMini TX power bug:** Keep `CONFIG_OV_TX_POWER_FIX=y` (`esp_wifi_set_max_tx_power(34)` = 8.5 dBm).
- **ESP32-C3 USB-Serial-JTAG flashing:** Always pass `--after watchdog_reset`; probe chip/MAC dynamically via `/sys/class/tty/ttyACM*/device/../serial`.
- **CSS theme cascade:** `:root, html[data-theme="green"]` must appear **before** `amber`, `white`, and `light`.
- **Remove `firmware/components` symlink** immediately after running `scripts/export_firmware.sh` or `idf.py` in `firmware/` (source cache: `/home/abhishek/esp-voice-studio/firmware/components`).
- **Never commit** `build/`, `sdkconfig`, `sdkconfig.old`, or any secrets/tokens.
- **Ask before flashing any board or changing the partition table.**
- **User language preference:** Short, friendly Hinglish with clickable `file://` links.

---

## 6. Optional Next Steps

- Flash latest Hub `web/firmware/esp_voice_studio.bin` (`0x20000`, NVS safe) to enable Fixes #2–#4, `ESP8266`, and Node Roles/Sensors on live hardware.
- Rebuild/flash Node #1 and Node #2 with unified Kconfig firmware (`defaults_node1.conf` / `defaults_node2.conf`) to activate Fixes #1, #4, #5 on hardware.
- Optionally map voice commands to **Room 2 (`node_id: 2`, `pin: 8`)** or build **Node 3** WLED Dual Bridge via `web/espnow-generator.html`.
