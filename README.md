# OffVoice — ESP32-S3 Offline Voice Control Ecosystem

**Created by Abhishek** · 100% Offline · No Cloud · No Coding Required

OffVoice is a complete offline speech recognition platform for **ESP32-S3 (16 MB Flash, 8 MB OPI PSRAM)** powered by **Espressif ESP-SR** (`WakeNet9` `"Hi ESP"` + `MultiNet7` English with on-device `flite_g2p`). It ships with:

1. **ESP32-S3 Firmware** (`firmware/`) — wake word detection, custom speech command recognition, GPIO/relay/PWM/servo/buzzer/WS2812 action engine, NVS config store, built-in Wi-Fi Web Console, and USB-Serial-JTAG JSON bridge.
2. **Web Flasher & Command Studio** (`web/`) — modern CRT-themed browser app (Green / Amber / Ice phosphor themes, no scanlines) with 1-click **Web Serial** USB flashing, live command editing, real-time mic signal analyzer, wiring guide, APK download, and contact page.
3. **Native Android Companion App** (`android/`) — Kotlin + Jetpack Compose + Material 3 app supporting both **Wi-Fi HTTP** (`192.168.4.1` or LAN IP) and **USB OTG Serial** (`0x303A:0x1001`).
4. **Prebuilt Binaries** (`web/firmware/` & `web/downloads/`) — ready-to-flash ESP32-S3 images and installable Android APK (`OffVoice-v1.0.apk`).

---

## Repository Structure

```text
OffVoice/
├── firmware/                     # ESP-IDF v5.3.1 firmware for ESP32-S3
│   ├── CMakeLists.txt
│   ├── partitions.csv            # 16MB Flash: NVS + 2.5MB app + 6MB SR model
│   ├── sdkconfig.defaults.esp32s3
│   └── main/
│       ├── main.c                # Boot, NVS, Wi-Fi AP/STA, HTTP + Serial + SR init
│       ├── sr_engine.c/.h        # WakeNet9 + MultiNet7 + AFE (NS + AGC) pipeline
│       ├── mic_i2s.c/.h          # INMP441 I2S 16kHz 32-bit mono capture + diagnostics
│       ├── config_store.c/.h     # NVS JSON config persistence & validation
│       ├── action_engine.c/.h    # GPIO/relay/PWM/servo/buzzer/WS2812 controller
│       ├── web_server.c/.h       # Embedded HTTP REST API + offline UI server
│       ├── web_ui_html.h         # Built-in 100% offline CRT Wi-Fi Console
│       └── serial_bridge.c/.h    # USB-Serial-JTAG JSON bridge (@@VS@@ protocol)
├── web/                          # Browser Flasher & Live Studio (static site)
│   ├── index.html
│   ├── src/
│   │   ├── app.js                # Studio logic, theme switcher, waveform, CRUD
│   │   ├── flasher.js            # Web Serial esptool-js flasher
│   │   ├── serial_client.js      # Serialized @@VS@@ USB JSON client
│   │   └── styles.css            # Modern CRT phosphor themes (GRN / AMB / ICE)
│   ├── firmware/                 # Exported ESP32-S3 binaries + manifest.json
│   └── downloads/
│       └── OffVoice-v1.0.apk     # Android companion app (Debug APK, 20 MB)
├── android/                      # Android Studio project (Kotlin + Compose)
│   ├── app/src/main/java/com/example/offvoice/
│   │   ├── data/                 # Models, DataStore prefs, Wifi/USB transports, repo
│   │   └── ui/                   # Dashboard, Audio & SR, Wi-Fi & Pin, Live Events
│   ├── build.gradle.kts
│   └── gradle/libs.versions.toml
└── scripts/
    └── export_firmware.sh        # Rebuild & export binaries + merged image + manifest
```

---

## Quick Start (No Build Required)

### 1. Flash ESP32-S3 via Web Flasher
```bash
cd web
python3 -m http.server 8080
```
Open **`http://localhost:8080`** in **Google Chrome** or **Microsoft Edge**:
1. Connect ESP32-S3 via USB (native USB-Serial-JTAG `0x303A:0x1001`).
2. Select **`115200 baud (Native USB)`** and check **Erase entire flash** for first-time setup.
3. Click **Connect & Flash via USB**.
   - *Tip:* If it does not enter download mode automatically, hold **BOOT**, tap **RST**, then release **BOOT**.
4. After reboot, switch to **02 Command Studio** (USB) or connect to Wi-Fi **`VoiceStudio-XXXX`** (password: **`voicestudio`**) and open **`http://192.168.4.1`**.

### 2. Install the Android App
- Download `web/downloads/OffVoice-v1.0.apk` (also linked inside the web app's sidebar and Wi-Fi Console tab).
- Enable **Install unknown apps** and install.
- Connect phone to **`VoiceStudio-XXXX`** Wi-Fi (`voicestudio`) or plug in the ESP32-S3 over USB OTG.

---

## Hardware Wiring (Default)

| Peripheral | Module Pin | ESP32-S3 Pin | Notes |
| --- | --- | --- | --- |
| **INMP441 Mic** | VDD / GND | `3V3` / `GND` | 3.3 V only |
| **INMP441 Mic** | L/R | `GND` | Left channel (mono) |
| **INMP441 Mic** | SCK (BCLK) | **`GPIO 4`** | Configurable in Studio |
| **INMP441 Mic** | WS (LRC) | **`GPIO 5`** | Configurable in Studio |
| **INMP441 Mic** | SD (DOUT) | **`GPIO 6`** | Configurable in Studio |
| **Light / Relay 1** | Signal / IN1 | `GPIO 2` | `"turn on/off/toggle the light"` |
| **Fan / Relay 2** | Signal / IN2 | `GPIO 15` | `"turn on/off fan"` |
| **Servo Motor** | PWM | `GPIO 14` | `"open the door"` (120°) / `"close the door"` (0°) |
| **Piezo Buzzer** | + Signal | `GPIO 16` | `"play a beep"` (2 kHz) |
| **WS2812 RGB LED** | DIN | `GPIO 48` | Onboard DevKitC-1 RGB (`"turn on red/green/blue"`, `"all lights off"`) |

> **Warning:** Avoid **GPIOs `26–37`** — they are reserved internally for SPI Flash and Octal PSRAM on ESP32-S3.

### 2-Channel Relay Module Notes
OffVoice supports up to **24 GPIOs** (`MAX_GPIO_SLOTS = 24`).
- Wire `IN1 -> GPIO 2`, `IN2 -> GPIO 15`, `GND -> ESP32 GND`, `VCC -> 5V` (confirm logic input accepts 3.3 V).
- **Active-LOW relays** (`LOW = ON`, `HIGH = OFF`): set ON commands to **`gpio_low`** and OFF commands to **`gpio_high`**.
- **Active-HIGH relays**: use default **`gpio_high`** (ON) and **`gpio_low`** (OFF).
- **`gpio_toggle`** works for both! Test with relay LEDs before connecting AC mains.

---

## Preloaded Default Commands (Wake Word: `"Hi ESP"`)

| ID | Phrase | Action | GPIO / Details |
| --- | --- | --- | --- |
| 1 | `turn on the light` | `gpio_high` | GPIO 2 |
| 2 | `turn off the light` | `gpio_low` | GPIO 2 |
| 3 | `toggle the light` | `gpio_toggle` | GPIO 2 |
| 4 | `turn on fan` | `gpio_high` | GPIO 15 |
| 5 | `turn off fan` | `gpio_low` | GPIO 15 |
| 6 | `open the door` | `servo` | GPIO 14 (120°) |
| 7 | `close the door` | `servo` | GPIO 14 (0°) |
| 8 | `play a beep` | `buzzer` | GPIO 16 (2000 Hz, 250 ms) |
| 9 | `turn on red` | `rgb` | GPIO 48 (`#FF0000`) |
| 10 | `turn on green` | `rgb` | GPIO 48 (`#00FF00`) |
| 11 | `turn on blue` | `rgb` | GPIO 48 (`#0000FF`) |
| 12 | `all lights off` | `rgb` | GPIO 48 (`#000000`) |

Default SR settings: `min_prob = 0.20`, `listen_timeout_ms = 6000`, `continuous = true`, `mic_gain_pct = 200`.

---

## Building from Source

### 1. ESP32-S3 Firmware (ESP-IDF v5.3.1)

Large third-party components (`esp-sr` is ~273 MB) are excluded from Git via `.gitignore`. Place the required components inside `firmware/components/` before building:

- [`espressif/esp-sr`](https://github.com/espressif/esp-sr) (v2.x, ESP32-S3 `wn9_hiesp` + `mn7_en` + `flite_g2p`)
- `espressif__cjson` (`espressif/cjson` `1.7.19~2`)
- `espressif__dl_fft` (`espressif/dl_fft` `0.8.0`)
- `espressif__esp-dsp` (`espressif/esp-dsp` `1.8.0`)
- `led_strip` (`espressif/led_strip`)

Then build & flash:
```bash
source /path/to/esp-idf-v5.3.1/export.sh
cd firmware
idf.py set-target esp32s3
idf.py -DSDKCONFIG_DEFAULTS=sdkconfig.defaults.esp32s3 build
idf.py -p /dev/ttyACM0 flash monitor
```

To regenerate the static binaries in `web/firmware/` (including `esp-voice-studio-merged.bin` and `manifest.json`):
```bash
IDF_EXPORT=/path/to/esp-idf-v5.3.1/export.sh ./scripts/export_firmware.sh --rebuild
```

> **Note:** After upgrading firmware over an older board, click **Factory Reset** once in the Studio UI so old NVS settings (like old `min_prob` or 2-word commands) are replaced with the new defaults.

### 2. Android Companion App

Requirements: **Android Studio** (JDK 11+, Android SDK 35/37).

1. Open the **`android/`** directory in Android Studio.
2. Sync Gradle and wait for dependencies (`usb-serial-for-android`, OkHttp, Compose, DataStore, Navigation, kotlinx.serialization).
3. Run on a device or build an APK from CLI:
   ```bash
   cd android
   ./gradlew :app:assembleDebug
   ```
   Output: `android/app/build/outputs/apk/debug/app-debug.apk`.
4. To update the downloadable APK on the website, copy it to `web/downloads/OffVoice-v1.0.apk`.

### 3. Web Flasher & Studio (No Build Step)

`web/` is pure HTML/CSS/ES modules — host it on **GitHub Pages**, **Netlify**, **Vercel**, or locally via `python3 -m http.server 8080`.
> Web Serial requires **`localhost`** or **`HTTPS`** in desktop Chrome or Edge.

---

## API & Protocol Reference

### Wi-Fi HTTP REST API (Port 80)

| Method & Path | Purpose |
| --- | --- |
| `GET /` | Built-in offline CRT Wi-Fi Console (`web_ui_html.h`) |
| `GET /api/status` | Live state (`fw_version`, `listening`, `mic_rms`, `wakenet`, `multinet`, `active_commands`, `last_command`, `last_prob`, `ap_ssid`, `ap_ip`, `sta_ip`, `uptime_s`, `free_heap`, `free_psram`, `reload_errors`) |
| `GET /api/events` | Last 32 events (`ts_ms` boot uptime, `kind`, `text`, `cmd_id`, `prob`) |
| `GET /api/mic_test` | Probes LEFT & RIGHT I2S slots, returns `verdict`, `hint`, `left`/`right` stats |
| `GET /api/config` | Full NVS JSON config (`device_name`, `wifi`, `mic`, `sr`, `commands`) |
| `POST /api/config` | Validate & save full config; returns `{ ok, reboot_required, error }` |
| `POST /api/test` | Execute a single `action` object immediately |
| `POST /api/reset` | Restore default commands & settings |
| `POST /api/reboot` | Restart ESP32-S3 |

### USB Serial JSON Bridge (`115200 baud`, prefix `@@VS@@`)

Send newline-terminated JSON:
- `{"cmd":"ping"}`
- `{"cmd":"get_status"}`
- `{"cmd":"get_config"}`
- `{"cmd":"set_config","data":{...}}`
- `{"cmd":"test_action","action":{...}}`
- `{"cmd":"mic_test"}`
- `{"cmd":"reset_config"}`
- `{"cmd":"reboot"}`

Responses start with `@@VS@@` (e.g. `@@VS@@{"type":"status","data":{...}}`). Lines without `@@VS@@` are standard ESP-IDF log output.

---

## How to Modify & Customize

- **Change default commands / thresholds:** Edit `load_defaults()` in `firmware/main/config_store.c` and rebuild.
- **Adjust SR pipeline (WakeNet / MultiNet / AFE NS & AGC):** Edit `firmware/main/sr_engine.c`.
- **Add new hardware actions:** Extend `action_engine_execute()` in `firmware/main/action_engine.c` and add the type string in `web/src/app.js`, `firmware/main/web_ui_html.h`, and `android/.../Models.kt`.
- **Customize CRT themes:** Edit `:root` / `[data-theme="green|amber|ice"]` CSS variables in `web/src/styles.css`, `firmware/main/web_ui_html.h`, and `android/.../CrtTheme.kt`.
- **Tune MultiNet7 recognition accuracy:**
  - Use **3–4 word distinct English phrases** (e.g. `"turn on blue"` scores higher than `"blue light"`).
  - Run **Mic Test** first — `mic_i2s.c` shifts `r >> 15` (2× base gain), so `gain_pct = 200` equals 4× total gain. Avoid clipping (`±32700`).
  - Typical `min_prob`: `0.15` (sensitive), `0.20` (balanced), `0.25+` (strict).

---

## Key Validation Rules

- **Max commands:** `32`
- **Phrase:** English letters & spaces only, length `2..63`
- **Safe GPIOs:** `0..48` (blocked: `26..37`); `status_led_pin` allows `-1` to disable
- **Mic Gain:** `10..500%` · **Timeout:** `2000..20000 ms` · **Min Prob:** `0.05..0.99`
- **SoftAP Password:** empty (open) or `>= 8` characters
- **Action Types:** `gpio_high`, `gpio_low`, `gpio_toggle`, `gpio_pulse`, `pwm`, `servo`, `buzzer`, `rgb`, `log_only`

---

## Contact & Credits

**Created by Abhishek**

- **Email:** [iam.abhishekkumar.dev@gmail.com](mailto:iam.abhishekkumar.dev@gmail.com)
- **Phone / WhatsApp:** [+91 6205279858](https://wa.me/916205279858)
