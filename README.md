<div align="center">

# OffVoice

**100% Offline ESP32-S3 Voice Assistant & Multi-Room ESP-NOW Smart-Home Ecosystem**

*No Cloud · No Subscription · No Coding Required*

![ESP-IDF](https://img.shields.io/badge/ESP--IDF-v5.3.1-E7352C?logo=espressif&logoColor=white)
![Target](https://img.shields.io/badge/Hub-ESP32--S3%20(16MB%2F8MB)-00979D)
![Nodes](https://img.shields.io/badge/Nodes-ESP32--C3%20%7C%20ESP32%20%7C%20ESP8266-334155)
![Android](https://img.shields.io/badge/Android-Kotlin%20%2B%20Compose-3DDC84?logo=android&logoColor=white)
![Offline](https://img.shields.io/badge/Privacy-100%25%20Offline-0F172A)

**Created by Abhishek**

[![Flash in Browser — No Download](https://img.shields.io/badge/⚡%20Try%20Live%20Web%20Flasher-No%20Download%20Required-10B968?style=for-the-badge&logo=googlechrome&logoColor=white)](https://iam-offespdev.github.io/offvoice/)
[![WLED Code Generator](https://img.shields.io/badge/WLED%20%2F%20ESP--NOW-Code%20Generator-0F172A?style=for-the-badge)](https://iam-offespdev.github.io/offvoice/espnow-generator.html)
[![Download Android APK](https://img.shields.io/badge/Android%20APK-14%20MB%20(No%20R8)-3DDC84?style=for-the-badge&logo=android&logoColor=white)](./web/downloads/OffVoice-v1.0.apk)
[![Overview PDF](https://img.shields.io/badge/Concept%20Deck-PDF-E7352C?style=for-the-badge)](./OffVoice_Concept_Overview.pdf)

<br>

<img src="./docs/assets/offvoice-hero.jpg" alt="OffVoice ESP32-S3 Offline Voice Assistant" width="880" />

</div>

---

## Why OffVoice vs Cloud Smart Speakers?

| Feature | Cloud Speakers (Alexa / Google) | **OffVoice** |
| --- | --- | --- |
| **Hardware Cost (Hub)** | ₹3,500–₹10,000+ (USD 40–100+) | **≈ ₹450–₹650 (USD 6–8)** (ESP32-S3 + INMP441) |
| **Extra Room Node Cost** | ₹1,500–₹3,000+ per smart plug/hub | **≈ ₹150–₹250 (USD 2–3)** (ESP32-C3 / ESP8266) |
| **Resources Used** | Multi-core SoC + huge cloud GPU clusters | **Single 240 MHz chip · 8 MB PSRAM · all inside `2.1 MB` of app flash (33% free)!** |
| **Power Consumption** | ≈ 3–8 W+ always-on | **< 0.6 W typical idle** (USB 5 V) |
| **Internet Required** | Yes (stops when Wi-Fi drops) | **No — 100% Offline** |
| **Audio Privacy** | Uploaded to cloud servers | **Never leaves the ESP32-S3** |
| **Monthly Fee / API Keys** | Subscription / cloud accounts | **₹0 / Free forever** |
| **Custom Commands** | Skills / routines / coding | **Up to 80 phrases (no coding)** |
| **Voiceprint Lock** | Cloud-side accounts | **On-device 16-D lock (`5/5` enroll)** |
| **Multi-Room & WLED** | Cloud bridge / extra hubs | **Built-in ESP-NOW + Official WLED bridge** |
| **Setup & Flashing** | App + account pairing | **Chrome Web Flasher (no download!)** |

> **All of this on one tiny microcontroller:** WakeNet9 (`"Alexa"`) + MultiNet7 (80 commands) + 16-D Voiceprint Lock + 17 WLED effects with FFT music sync + offline Wi-Fi Web UI + hardened REST API + 16-node ESP-NOW hub — all inside **2.1 MB** of app flash!

---

## Overview

**OffVoice** turns an **ESP32-S3 (16 MB Flash, 8 MB OPI PSRAM)** and an **INMP441** microphone into a completely offline voice hub powered by **Espressif ESP-SR** (`WakeNet9` **`"Alexa"`** + `MultiNet7` English with on-device `flite_g2p`). It controls local peripherals (GPIO, relays, PWM, servo, buzzer, 17 WLED effects with music sync) and wireless **ESP-NOW** smart-home rooms across **ESP32-C3**, **ESP32**, **ESP32-S3**, and **ESP8266** nodes — with zero internet dependency.

### Key Highlights

- **Offline Voice Engine:** `WakeNet9` (`"Alexa"`) + `MultiNet7` supporting up to **80 custom English commands** (`DET_MODE_90` / `DET_MODE_95`), DC-blocker filter, and real-time mic diagnostics.
- **Offline Speaker Verification (Voiceprint Lock):** On-device `16-D` speaker embedding (`5/5` enrollment, adaptive learning, adjustable strictness & lock toggle).
- **Multi-Output Status Feedback:** Customizable cues across WS2812 RGB, single GPIO LED, 3 dedicated Wake/Listen/OK LEDs, buzzer chimes, and Night Mode.
- **17 Built-in WLED Effects + Music Sync:** Onboard/strip WS2812 control driven directly by INMP441 audio levels.
- **Multi-Room ESP-NOW Ecosystem:**
  - Supports **ESP32-S3**, **ESP32 Classic**, **ESP32-C3**, and **ESP8266** nodes.
  - **Node Roles:** `Relay / Output` (`1–8 CH`), `Sensor Node` (`0` relays allowed — live `temp`, `hum`, `pir`, `lux`, `bat`, `sens`), `Button / Remote`, and `Mixed (Out + Sensor)`.
  - **Unified Kconfig C3 Node Firmware** (`firmware_node_c3/`) with Hub MAC allowlisting, strict `"op"` validation, automatic **1–13 channel discovery** (`ch_req`/`ch_ack`), broadcast heartbeats, and `8.5 dBm` (`34`) TX fix for ESP32-C3 SuperMini.
  - **Standalone WLED / ESP-NOW Code Generator** (`web/espnow-generator.html`) generating **Official WLED 13-byte WiZmote** remote sketches, **Dual Bridge** (OffVoice + Push Button → WLED), `0–8` device nodes, and matching `remote.json`.
- **Hardened Embedded HTTP API:** Optional constant-time token/PIN auth (`X-OffVoice-Token`), restricted CORS (no `*`), timeout retry cap (`3` retries), and masked Wi-Fi passwords (`"********"`) that are never overwritten on save.
- **4 High-Contrast Themes:** **Light** (crisp high-contrast white), **White** (White Phosphor), **IBM** (Classic Amber), and **Green** (CRT Green default) across Web Studio, Generator, and Android (`WHT`/`GRN`/`AMB`/`ICE`).
- **3 Interfaces, 1 Hub:** Browser **Web Flasher & Command Studio**, built-in offline **Wi-Fi Console** (`192.168.4.1`), and **Native Android Companion App** (Wi-Fi HTTP + USB OTG Serial).

<p align="center">
  <img src="./docs/assets/offvoice-rooms.jpg" alt="Multi-Room ESP-NOW Smart Home Concept" width="760" />
</p>

---

## How WakeNet9 + MultiNet7 Work Offline

OffVoice uses **Espressif's ESP-SR** framework on top of **ESP-IDF v5.3.1** so wake-word detection and speech-command recognition run **100% locally inside the ESP32-S3** — no cloud, no internet, no audio leaving your home.

<p align="center">
  <img src="./docs/assets/espsr-pipeline.png" alt="ESP-SR Voice Processing Architecture" width="820" />
</p>
<p align="center"><sub><i>ESP-SR framework overview (credit: Espressif). OffVoice runs the released English <b>WakeNet9 (<code>wn9_alexa</code>)</b> + <b>MultiNet7 (<code>mn7_en</code>)</b> models on ESP-IDF v5.3.1.</i></sub></p>

### Inside the Two-Stage AI Pipeline

1. **Audio Front-End (INMP441 → AFE):** Captures `16 kHz / 32-bit` mono I2S audio, applies a `~90 Hz` **DC-blocker** filter, and feeds Espressif's **AFE** (`vadnet1_medium` Voice Activity Detection + WakeNet AGC) so background hum and volume swings stay under control.
2. **Stage 1 — WakeNet9 (`wn9_alexa`):** Always listening in the background. It turns the incoming audio waveform into an **MFCC spectrogram** and runs a compact neural network (**CNN + LSTM** layers) to output the probability of the wake word **`"Alexa"`**. Supports `DET_MODE_90` (Sensitive) and `DET_MODE_95` (Strict).
3. **Stage 2 — MultiNet7 (`mn7_en` + `flite_g2p`):** Activates **only after** WakeNet9 fires. Using on-device **grapheme-to-phoneme (`flite_g2p`)** and an FST decoder, it matches up to **80 custom English phrases** edited live from Web Studio / Wi-Fi UI / Android — **no retraining and no reflashing needed** when you add or rename commands!
4. **Voiceprint Lock + Action Engine:** Optionally verifies the `16-D` speaker embedding (`vs_spk`), then executes local GPIO / WLED / Scenes or fires low-latency **ESP-NOW** packets to room nodes.

<p align="center">
  <img src="./docs/assets/wakenet-flow.jpg" alt="WakeNet Waveform to MFCC and Neural Network Flow" width="760" />
</p>
<p align="center"><sub><i>WakeNet pipeline: Raw audio waveform &rarr; MFCC spectrogram features &rarr; compact neural layers (CNN/LSTM) &rarr; wake-word confidence score.</i></sub></p>

| Stage | Model / Module | Role in OffVoice | Runs When |
| --- | --- | --- | --- |
| **Capture + Filter** | `mic_i2s` + `vadnet1_medium` | Clean `16 kHz` audio + DC block + VAD/AGC | Always on |
| **Wake Word** | **`WakeNet9` (`wn9_alexa`)** | Detects **`"Alexa"`** with low CPU/RAM | Always on |
| **Command AI** | **`MultiNet7` (`mn7_en`)** | Matches up to **80 custom English phrases** | After wake (`2–20 s`) |
| **Speaker Lock** | `speaker_id` (`16-D`) | Optional offline Voiceprint verification | On wake/command |

---

## Prebuilt Releases

Ready to flash and install without compiling from source:

| Artifact | Path | Size | Notes |
| --- | --- | --- | --- |
| **Hub App Binary** | [`web/firmware/esp_voice_studio.bin`](./web/firmware/esp_voice_studio.bin) | `2.1 MB` | Flash at `0x20000` (preserves NVS) |
| **Hub Merged Binary** | [`web/firmware/esp-voice-studio-merged.bin`](./web/firmware/esp-voice-studio-merged.bin) | `6.4 MB` | Full first-time image at `0x0` |
| **SR Models** | [`web/firmware/srmodels.bin`](./web/firmware/srmodels.bin) | `3.2 MB` | `wn9_alexa` + `mn7_en` at `0x320000` |
| **Node #1 (2-CH Relay)** | [`firmware_node_c3/node1_room1_relay.bin`](./firmware_node_c3/node1_room1_relay.bin) | `768 KB` | ESP32-C3, Active-LOW G21/G20 |
| **Node #2 (Onboard LED)** | [`firmware_node_c3/node2_room2_onboard_led.bin`](./firmware_node_c3/node2_room2_onboard_led.bin) | `768 KB` | ESP32-C3, Active-LOW G8 |
| **Android Companion APK** | [`web/downloads/OffVoice-v1.0.apk`](./web/downloads/OffVoice-v1.0.apk) | `14 MB` | Signed un-minified release APK (3 merged DEX, no R8) |

> Scan [`web/downloads/offvoice-apk-qr.png`](./web/downloads/offvoice-apk-qr.png) or open the Web Studio sidebar to download the APK directly to your phone.

---

## Repository Structure

```text
OffVoice/
├── firmware/                     # ESP-IDF v5.3.1 Hub firmware (ESP32-S3)
│   ├── partitions.csv            # 16 MB Flash layout (NVS + 3 MB app + SR models)
│   ├── sdkconfig.defaults.esp32s3
│   └── main/
│       ├── main.c                # Boot, NVS, Wi-Fi AP/STA, HTTP + Serial + SR init
│       ├── sr_engine.c/.h        # WakeNet9 ("Alexa") + MultiNet7 + AFE pipeline
│       ├── speaker_id.c/.h       # Offline 16-D Voiceprint Lock & auto-adapt
│       ├── mic_i2s.c/.h          # INMP441 I2S capture + DC blocker + diagnostics
│       ├── espnow_bridge.c/.h    # Multi-node ESP-NOW, sensor telemetry & ch_req/ch_ack
│       ├── action_engine.c/.h    # GPIO/relay/PWM/servo/buzzer/scene/feedback engine
│       ├── wled_fx.c/.h          # 17 WS2812 effects + INMP441 music sync
│       ├── config_store.c/.h     # NVS JSON blob, validation, roles & secret masking
│       ├── web_server.c/.h       # Auth-protected HTTP API + bounded body reader
│       ├── web_ui_html.h         # Built-in 100% offline Wi-Fi Console
│       └── serial_bridge.c/.h    # USB-Serial-JTAG JSON bridge (@@VS@@ protocol)
├── firmware_node_c3/             # Unified ESP-IDF v5.3.1 ESP32-C3 Node firmware
│   ├── main/
│   │   ├── Kconfig.projbuild     # Node ID, name, MAC allowlist, pins & TX fix config
│   │   └── main.c                # Unified 0–4 CH node w/ channel discovery & Hub auth
│   ├── defaults_node1.conf       # Room 1 preset (2-CH relay G21 Fan / G20 Light)
│   ├── defaults_node2.conf       # Room 2 preset (Onboard LED G8)
│   └── *.bin                     # Prebuilt C3 node binaries
├── web/                          # Static Web Studio & Flasher (GitHub Pages ready)
│   ├── index.html                # Main Flasher, Studio, ESP-NOW, Scenes, Contact
│   ├── espnow-generator.html     # Standalone ESP-NOW & Official WLED Code Generator
│   ├── src/
│   │   ├── app.js                # Studio logic, themes, sensor cards, .ino generator
│   │   ├── flasher.js            # Web Serial esptool-js flasher
│   │   ├── serial_client.js      # Serialized @@VS@@ USB JSON client
│   │   └── styles.css            # Light / White / IBM / Green themes
│   ├── firmware/                 # Exported Hub binaries + manifest.json
│   └── downloads/                # OffVoice-v1.0.apk (14 MB) + QR code
├── android/                      # Kotlin + Jetpack Compose + Material 3 app
│   └── app/src/main/java/com/example/offvoice/
│       ├── data/                 # Models, prefs, Wi-Fi (X-OffVoice-Token) & USB Serial
│       └── ui/                   # Dashboard, Audio/Feedback/Voiceprint, ESP-NOW, WLED
├── examples/espnow_node/         # Classic Arduino ESP-NOW example sketch
├── scripts/export_firmware.sh    # Rebuild & export Hub binaries + merged image + manifest
└── OffVoice_Concept_Overview.pdf # 7-slide architecture & concept presentation
```

---

## Quick Start

### 1. Run Web Flasher & Studio
```bash
python3 -m http.server 8080 --bind 127.0.0.1 --directory web
```
Open in **Chrome** or **Edge**:
- **Web Studio & Flasher:** `http://127.0.0.1:8080/`
- **ESP-NOW & WLED Code Generator:** `http://127.0.0.1:8080/espnow-generator.html`

First-time Hub flash:
1. Connect ESP32-S3 via native USB (`0x303A:0x1001`).
2. Select **`115200 baud (Native USB)`** and click **Connect & Flash via USB**.
   - *Tip:* If auto-reset fails, hold **BOOT**, tap **RST**, then release **BOOT**.
3. Switch to **Command Studio** (USB) or connect to Wi-Fi **`VoiceStudio-XXXX`** (password: **`voicestudio`**) and open **`http://192.168.4.1`**.

### 2. Install the Android App
1. Download [`OffVoice-v1.0.apk`](./web/downloads/OffVoice-v1.0.apk) (`14 MB`, un-minified release build).
2. Enable **Install unknown apps** and install.
3. Connect over **Wi-Fi** (`192.168.4.1` / LAN IP) or **USB OTG Serial**.

---

## Hardware Wiring (Hub Defaults)

| Peripheral | Module Pin | ESP32-S3 Pin | Notes |
| --- | --- | --- | --- |
| **INMP441 Mic** | VDD / GND / L/R | `3V3` / `GND` / `GND` | 3.3 V only, mono left channel |
| **INMP441 Mic** | SCK / WS / SD | **`GPIO 4 / 5 / 6`** | Configurable in Studio |
| **Status LED (GPIO)** | + / - | `GPIO 7` *(optional)* | Supports WS2812, single LED, or 3-LED mode |
| **WS2812 RGB / Strip** | DIN | `GPIO 48` | 17 WLED effects + music sync |
| **Default Light / Fan** | IN1 / IN2 | `GPIO 2` / `GPIO 15` | Configurable (`gpio_high` / `gpio_low` / `toggle`) |
| **Servo / Buzzer** | Signal | `GPIO 14` / `GPIO 16` | Configurable per command |

> **GPIO Safety Rules**
> - **ESP32-S3:** Avoid `26–37` (internal Flash/PSRAM).
> - **ESP32 Classic:** Avoid `6–11` (flash); `34–39` are input-only.
> - **ESP32-C3:** Avoid `12–17` (flash); `18–19` are USB-JTAG; `2, 8, 9` are strapping pins.
> - **ESP8266:** Valid `0–16`; avoid `6–11` (flash); `16 (D0)` has no `INPUT_PULLUP`; `0, 2, 15` are strapping pins.

---

## Building from Source

### 1. ESP32-S3 Hub Firmware (ESP-IDF v5.3.1)

Place the required external components under `firmware/components/` (excluded from Git):
- `esp-sr` (v2.x — `wn9_alexa` + `mn7_en` + `flite_g2p`)
- `espressif__cjson`, `espressif__dl_fft`, `espressif__esp-dsp`, `led_strip`

```bash
source /path/to/esp-idf-v5.3.1/export.sh
./scripts/export_firmware.sh --rebuild
```
To update **only the app** on an existing board **without wiping NVS**:
```bash
python3 -m esptool --chip esp32s3 --port /dev/ttyACM0 -b 460800 \
  write_flash 0x20000 web/firmware/esp_voice_studio.bin
```

### 2. ESP32-C3 Node Firmware (Unified Kconfig)

```bash
source /path/to/esp-idf-v5.3.1/export.sh
cd firmware_node_c3

# Room 1 (2-CH Active-LOW Relay: G21 Fan, G20 Light)
idf.py -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;defaults_node1.conf" build

# Room 2 (Onboard Blue LED: G8)
idf.py -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;defaults_node2.conf" build

# Flash over USB-Serial-JTAG (recommended watchdog_reset)
python3 -m esptool --chip esp32c3 --port /dev/ttyACM0 --after watchdog_reset \
  write_flash 0x0 build/bootloader/bootloader.bin \
              0x8000 build/partition_table/partition-table.bin \
              0x10000 build/offvoice_node_c3.bin
```

### 3. Official WLED Integration

Open **`web/espnow-generator.html`** → select **`Node 3: WLED + OffVoice Dual (G2)`** (or **`WLED Remote Only`**) to generate:
- Arduino `.ino` emitting exact **13-byte WiZmote ESP-NOW packets** (optional OffVoice bridge + heartbeat)
- Matching **`remote.json`** for `http://<wled-ip>/edit`

In Official WLED (`Config → WiFi Setup`): enable **Disable WiFi Sleep**, enable **Wireless Remote / ESP-NOW**, match the Wi-Fi channel, press the button once, and click **`+`** next to **Last device seen**.

### 4. Android Companion App

```bash
cd android
ANDROID_HOME=/path/to/Android/Sdk ./gradlew assembleRelease --no-daemon --no-configuration-cache
```
> Keep the release build **un-minified** (no R8) unless custom ProGuard keep rules are configured and verified.

---

## REST API & Serial Protocol

### HTTP REST API (Port 80)

When `wifi.api_pin` is configured, all `/api/*` endpoints require header **`X-OffVoice-Token: <pin>`** (or `?token=<pin>`). CORS is restricted to `http://192.168.4.1`, `http://127.0.0.1`, and `http://localhost`.

| Endpoint | Description |
| --- | --- |
| `GET /` | Offline Wi-Fi Console (`web_ui_html.h`) |
| `GET /api/status` | Runtime telemetry (mic RMS, SR state, heap/PSRAM, IP, uptime) |
| `GET /api/events` | Recent wake/command/system events |
| `GET /api/mic_test` | I2S LEFT/RIGHT slot diagnostic & verdict |
| `GET / POST /api/config` | Load/save NVS JSON config (`ap_pass`/`sta_pass`/`api_pin` masked as `"********"`) |
| `GET / POST /api/led` | WLED effect, color, brightness & music sync |
| `GET /api/nodes` | ESP-NOW nodes, online status, RSSI, state mask, `role` & live `sensors` |
| `GET / POST /api/speaker` | Voiceprint Lock status & settings |
| `POST /api/speaker/enroll` \| `/reset` | Start enrollment (`5/5`) or clear voiceprint |
| `POST /api/test` | Trigger a single action immediately (`op`: `0`=OFF, `1`=ON, `2`=TOGGLE) |
| `POST /api/reset` \| `/reboot` | Factory reset config or restart Hub |

### USB Serial JSON Bridge (`115200 baud`, prefix `@@VS@@`)

Send newline-delimited JSON: `ping`, `get_status`, `get_config`, `set_config`, `test_action`, `mic_test`, `get_led`, `set_led`, `get_nodes`, `get_speaker`, `set_speaker`, `spk_enroll`, `spk_reset`, `reset_config`, `reboot`. Responses are prefixed with `@@VS@@`.

### ESP-NOW Heartbeat & Discovery JSON

- **Heartbeat (Broadcast `FF:FF:FF:FF:FF:FF`):**
  `{"v":1,"hb":1,"id":3,"name":"Room 3","st":0,"temp":28.4,"hum":61,"pir":1,"lux":120,"bat":95}`
- **Channel Discovery:** Node broadcasts `{"v":1,"ch_req":1,"id":<id>}` → Hub replies `{"v":1,"ch_ack":1,"ch":<ch>,"id":<id>}`.

---

## Key Limits

- **Max Voice Commands:** `80` (`2..63` chars, English letters & spaces)
- **Max ESP-NOW Nodes:** `16` (`0–8` outputs for `sensor`/`remote`, `1–8` for `relay`/`multi`)
- **Max Scenes:** `12` (up to `6` steps each)
- **Mic Gain:** `10–500%` · **Listen Timeout:** `2000–20000 ms` · **Min Prob:** `0.05–0.99`
- **Action Types:** `gpio_high`, `gpio_low`, `gpio_toggle`, `gpio_pulse`, `pwm`, `servo`, `buzzer`, `rgb`, `wled`, `espnow`, `scene`, `feedback`, `log_only`

---

## Contact

**Created by Abhishek** · [iam.abhishekkumar.dev@gmail.com](mailto:iam.abhishekkumar.dev@gmail.com)
