# OffVoice — Agent Handoff Summary

> Read this file first if you are a new AI agent continuing work on **OffVoice**.

- **Repository:** `/home/abhishek/OffVoice`
- **Remote:** `https://github.com/iam-offespdev/offvoice` (`main` branch)
- **Last Verified Commit:** `4329fc8` (`HEAD -> main, origin/main` — clean & pushed)
- **Prior Conversation ID:** `78ca461d-ea6f-4a3e-8f79-a263f03a9766`
- **Transcript:** `/home/abhishek/.gemini/antigravity-cli/brain/78ca461d-ea6f-4a3e-8f79-a263f03a9766/.system_generated/logs/transcript.jsonl`
- **Overview PDF:** `/home/abhishek/OffVoice/OffVoice_Concept_Overview.pdf` (7 widescreen slides, `1,708,357` bytes)
- **ESP-IDF Environment:** `/home/abhishek/esp-idf-v5.3.1` (ESP-IDF v5.3.1)

---

## 1. What OffVoice Is

100% offline **ESP32-S3** voice assistant + multi-room **ESP-NOW** smart-home ecosystem:
- **Hub (ESP32-S3):** Wake word (`Alexa` only, `DET_MODE_90`), up to 80 offline voice commands, offline Speaker Verification / Voiceprint Lock (`16-D`, `vs_spk`), multi-output status feedback (WS2812 + single GPIO LED + 3 dedicated Wake/Listen/OK LEDs + buzzer chimes + Night mode), built-in Wi-Fi UI (`firmware/main/web_ui_html.h`).
- **Nodes (ESP32-C3 Mini):** Standalone ESP-IDF v5.3.1 project in `firmware_node_c3/` with 2-way state sync and broadcast heartbeats.
- **Web Studio / Flasher:** `web/` (`index.html`, `src/app.js`, `src/styles.css`, `src/flasher.js`, `src/serial_client.js`) with responsive 2-row ESP-NOW node cards and **3 CRT themes only**: `White` (White Phosphor), `IBM` (Classic IBM Amber), and `Green` (CRT Green, default).
- **Android Companion App:** Prebuilt full un-minified release APK at `web/downloads/OffVoice-v1.0.apk` (`13,898,246` bytes, ~14 MB, 3 merged DEX files, no R8) + QR code `web/downloads/offvoice-apk-qr.png`.

---

## 2. Live Hardware Inventory

| Device | Chip | MAC / Address | Hardware & Notes |
| --- | --- | --- | --- |
| **Hub** | ESP32-S3 | STA: `68:9D:D2:C3:48:C8`<br>SoftAP: `68:9D:D2:C3:48:C9` | SoftAP-only mode (`VoiceStudio-48C9` / `voicestudio`, Channel `1`). NVS holds **14 active voice commands** (commands 19–22 target `node_id: 1`; **none** mapped to `node_id: 2` yet), `wake_mode=0`, `gain_pct=315`, `min_prob=0.19`, `listen_timeout_ms=8210`, `fb.gpio_en=true`, `fb.gpio_pin=7`, `SPK_ID enrolled=1 (5/5) mode=1 (Medium) auto=1 lock=0`. |
| **Node #1 (`Room 1`)** | ESP32-C3 Mini | `90:DA:72:87:43:78` | 2-CH Active-LOW blue relay (`GPIO 21` = Fan [bit 0], `GPIO 20` = Light [bit 1]). Requires `esp_wifi_set_max_tx_power(34)` (**8.5 dBm**) fix + Broadcast heartbeat (`FF:FF:FF:FF:FF:FF`). |
| **Node #2 (`Room 2`)** | ESP32-C3 Mini | `AC:27:6E:F4:E5:E4` | Onboard blue LED (`GPIO 8`, Active-LOW, 2 quick boot blinks) + Broadcast heartbeat (`FF:FF:FF:FF:FF:FF`). |

Live 3-board test passed (`6/6 TX OK`, `0 TX FAIL`, RSSI around `-43` to `-47 dBm`).

---

## 3. Key Paths & Artifacts

- **Hub Firmware Bins:** `web/firmware/`
  - `esp_voice_studio.bin` (`2,095,280` bytes)
  - `esp-voice-studio-merged.bin` (`6,616,987` bytes)
  - `bootloader.bin`, `partition-table.bin`, `srmodels.bin`, `manifest.json`
- **ESP32-C3 Node Firmware:** `firmware_node_c3/`
  - `node1_room1_relay.bin` (`785,744` bytes) — source backup: `main/main_node1_relay.c.bak`
  - `node2_room2_onboard_led.bin` (`785,552` bytes) — source backup: `main/main_node2_led.c.bak` (currently matches `main/main.c`)
- **Web Studio:** `web/index.html`, `web/src/app.js`, `web/src/styles.css` (cache-busted with `?v=20261223g`)
- **Android APK:** `web/downloads/OffVoice-v1.0.apk` (`20,511,496` bytes)

---

## 4. Critical Gotchas & Fixes Already Learned

1. **Unicast vs Broadcast heartbeats:** Hub runs in SoftAP-only mode (`:C9`). Heartbeats sent to Hub STA MAC (`:C8`) are silently dropped. Always send ESP-NOW heartbeats to **Broadcast (`FF:FF:FF:FF:FF:FF`)**.
2. **ESP32-C3 SuperMini TX power bug:** Node #1 (`90:DA:72:87:43:78`) fails all TX at `44–78` (11–19.5 dBm). Setting `esp_wifi_set_max_tx_power(34)` (8.5 dBm) fixes it completely.
3. **ESP32-C3 USB-Serial-JTAG flashing:** Always pass `--after watchdog_reset` so the chip doesn't stay stuck in `DOWNLOAD` mode (`boot:0x7`). Always probe chip/MAC dynamically before flashing when multiple boards are plugged in, because `/dev/ttyACM*` re-enumerates across resets.
4. **CSS theme cascade:** `:root, html[data-theme="green"]` must appear **before** `html[data-theme="amber"]` and `html[data-theme="white"]` so `White` and `IBM` themes properly override defaults.
5. **Android R8 minification:** Enabling R8 (`optimization { enable = true }`) shrank the APK from ~20 MB to ~2.5 MB and broke the app. Keep it un-minified unless proper ProGuard keep rules are added and tested.
6. **`test_action` API:** Expects integer `op` (`1`=ON, `0`=OFF, `2`=TOGGLE), not string `"on"`/`"off"`.

---

## 5. Rules / Constraints

- **Do NOT wipe Hub NVS** (preserve the 14 active commands, `wake_mode=0`, `gain_pct=315`, `GPIO 7` LED, and `5/5` voiceprint).
- **Keep Android APK un-minified (~20 MB).**
- **Keep only the 3 CRT themes** (`White`, `IBM`, `Green`) in Web Studio unless explicitly asked to change them.
- **Remove the `firmware/components` symlink** immediately after running `scripts/export_firmware.sh`.
- **Never commit** `firmware_node_c3/build/`, `firmware_node_c3/sdkconfig`, `firmware_node_c3/sdkconfig.old`, or any secrets/tokens.
- **User language preference:** Concise, friendly Hinglish with clickable `file://` links.

---

## 6. Optional Next Steps

- Map voice commands to **Room 2 (`node_id: 2`, `pin: 8`)** in Web Studio / Wi-Fi UI / Android App.
- Next Hub firmware rebuild/flash will automatically include the updated `firmware/main/web_ui_html.h` (2-row ESP-NOW cards + broadcast `.ino` template).
