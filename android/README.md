# OffVoice — Offline ESP32-S3 Voice Studio Controller

**Created by Abhishek**

OffVoice is a Jetpack Compose Android app that configures, monitors, and tests an **offline ESP32-S3 voice-recognition board** running **WakeNet9 (`wn9_hiesp`, wake word `"Hi ESP"`)**, **MultiNet7 (`mn7_en`, on-device Flite G2P)**, **VADNet (`vadnet1_medium`)**, and an **INMP441 I2S microphone**. No cloud or internet connection is required—it talks directly to the ESP32-S3 over **Wi-Fi HTTP** (SoftAP or home LAN) or **USB Serial-JTAG**.

---

## 1. Key Features

- **Dual Transport:** Switch live between **Wi-Fi HTTP** (`http://192.168.4.1` SoftAP or saved LAN IPs) and **USB Serial-JTAG** (`115200` baud, Espressif `0x303A:0x1001`).
- **Voice Command Builder:** Create, edit, toggle, delete, and live-test up to **32** voice commands with client-side validation and 9 action types:
  - `gpio_high`, `gpio_low`, `gpio_toggle`, `gpio_pulse`, `pwm`, `servo`, `buzzer`, `rgb` (WS2812), `log_only`.
- **Live Signal Analyzer & Mic Diagnostics:** Real-time RMS waveform canvas and `/api/mic_test` diagnostic verdict (`OK`, `NO_SIGNAL`, `WRONG_CHANNEL`, `CLIPPING`, `TOO_QUIET`).
- **Live Latency Readout (ms):** Color-coded RTT shown in the top status pill (`READY · 26ms`), a dedicated Dashboard `LATENCY` card, and action feedback toasts (`Action triggered (35ms)!`).
- **Audio, SR & Wi-Fi Configuration:** Tune I2S pins, mic gain (`10–500%`), listen timeout (`2–20 s`), min confidence (`0.05–0.99`), continuous listening, status LED, SoftAP hotspot, and Home Wi-Fi (STA) settings.
- **Live Event Feed / Serial Console:** Filterable event stream (`command`, `wake`, `low_conf`, `timeout`) in Wi-Fi mode and raw serial console logs in USB mode with pause/resume, clear, and copy.
- **Retro CRT Phosphor Themes:** Persisted **GREEN** (`#34F586`), **AMBER** (`#FFAE24`), and **ICE** (`#38E0FF`) dark themes with matching vector branding and adaptive launcher icon.

---

## 2. Tech Stack & Build Config

| Item | Version / Value |
|---|---|
| Language / UI | Kotlin `2.2.10`, Jetpack Compose (BOM `2026.02.01`), Material 3 |
| Android SDK | `minSdk = 26`, `targetSdk = 35`, `compileSdk = 37`, AGP `9.5.3` |
| JVM Target | Java 11 |
| Navigation | `androidx.navigation:navigation-compose` `2.8.8` |
| Lifecycle / VM | `androidx.lifecycle:*` `2.11.1` |
| Persistence | `androidx.datastore:datastore-preferences` `1.1.3` |
| HTTP Client | `com.squareup.okhttp3:okhttp` `4.12.0` |
| USB Serial | `com.github.mik3y:usb-serial-for-android` `3.8.0` |
| JSON | `org.jetbrains.kotlinx:kotlinx-serialization-json` `1.8.0` |
| Icons | `material-icons-extended` (from Compose BOM) |
| Testing | JUnit `4.13.2`, AndroidX Test / Espresso / Compose UI Test |

**Permissions (`AndroidManifest.xml`):**
- `INTERNET`, `ACCESS_NETWORK_STATE`, `ACCESS_WIFI_STATE`
- Optional hardware feature: `android.hardware.usb.host` (`required="false"`) with `USB_DEVICE_ATTACHED` intent filter targeting [`usb_device_filter.xml`](app/src/main/res/xml/usb_device_filter.xml) (`VID 12346 / 0x303A`, `PID 4097 / 0x1001`).
- `android:usesCleartextTraffic="true"` (required for local `http://192.168.4.1` traffic).

---

## 3. Architecture Overview

OffVoice uses a clean **MVVM + Repository + Swappable Transport** architecture with unidirectional `StateFlow` updates:

```mermaid
flowchart TD
    UI["Compose UI Screens\n(Dashboard, Audio & SR, Wi-Fi & Pin, Live Feed)\n+ ConnectionBar + CommandEditorBottomSheet"]
    VM["MainViewModel\n(StateFlows, actions, validation, toasts)"]
    REPO["AppRepository\n(Unified adaptive polling loop,\npriority preemption mutex,\nDataStore hydration, validation)"]
    PREF["AppPreferences\n(DataStore: mode, URL, LAN IPs, CRT theme)"]
    TRANS["DeviceTransport interface"]
    WIFI["WifiTransport\n(OkHttp, Wi-Fi Network binding,\ntcpNoDelay, latency tracking)"]
    USB["UsbSerialTransport\n(usb-serial-for-android,\n115200 baud @@VS@@ JSON bridge)"]
    ESP["ESP32-S3 Firmware\n(SoftAP/LAN HTTP server + USB-Serial-JTAG\nWakeNet9 + MultiNet7 + Action Engine)"]

    UI <--> VM
    VM <--> REPO
    REPO <--> PREF
    REPO --> TRANS
    TRANS --> WIFI
    TRANS --> USB
    WIFI <--> ESP
    USB <--> ESP
```

### How State & Requests Flow
1. `MainActivity` lazily creates `AppPreferences`, `AppRepository`, and `MainViewModel`, and notifies `setAppForeground(true/false)` in `onStart()`/`onStop()` and `setActiveTab(route)` on navigation changes.
2. `AppRepository` hydrates persisted transport settings (`connection_mode`, `device_base_url`) from DataStore **before** firing the first request, preventing wasted startup timeouts to a stale URL.
3. A **single unified polling loop** runs on `Dispatchers.IO` and fetches `/api/status` (plus `/api/events` on the Live Feed tab in Wi-Fi mode, and auto-hydrates `/api/config` on the first successful status if missing).
4. User actions (`testAction`, `saveConfig`, `fetchConfig`, `runMicTest`, `resetConfig`, `rebootDevice`) go through `runUserCommand(...)`:
   - If polling is already failing (`consecutiveFailures > 0`), the stalled poll is **cancelled immediately** (`0ms`).
   - If the link is healthy, an in-flight poll gets up to a `400ms` grace window so it finishes cleanly without RST-flooding the single-threaded ESP32 HTTP server.
5. Every command response checks `res.ok` (not just HTTP 200), displays `res.error` when rejected by the ESP32, and appends round-trip latency (`XXms`) to feedback toasts.

---

## 4. Project Structure

```text
app/src/main/
├── AndroidManifest.xml                  # Permissions, cleartext HTTP, USB attach intent filter
├── java/com/example/offvoice/
│   ├── MainActivity.kt                  # Scaffold, NavHost (4 tabs), modal sheets, lifecycle hooks, toast dedup
│   ├── data/
│   │   ├── model/Models.kt              # @Serializable DTOs + ConnectionMode & CrtTheme enums
│   │   ├── pref/AppPreferences.kt       # DataStore Preferences wrapper & URL sanitizer
│   │   ├── repository/AppRepository.kt  # Polling scheduler, preemption mutex, config validation
│   │   └── transport/
│   │       ├── DeviceTransport.kt       # Transport interface (connectionState, logStream, API methods)
│   │       ├── WifiTransport.kt         # OkHttp REST client, Wi-Fi binding, tcpNoDelay, latency ms, logs
│   │       └── UsbSerialTransport.kt    # CDC-ACM USB serial driver, @@VS@@ framed JSON protocol
│   └── ui/
│       ├── MainViewModel.kt             # UI StateFlows, command CRUD, save/test/mic/reset/reboot actions
│       ├── theme/
│       │   ├── CrtTheme.kt              # Active theme: GreenCrt, AmberCrt, IceCrt + LocalCrtColors
│       │   ├── Color.kt / Theme.kt / Type.kt  # Starter template theme files (unused at runtime)
│       ├── components/
│       │   ├── ConnectionBar.kt         # TopConnectionBar (logo, credit, live ms pill) & ConnectionSettingsSheet
│       │   ├── CommandCard.kt           # Individual voice command row with toggle, Test, Edit, Delete
│       │   ├── CommandEditorBottomSheet.kt  # Add/Edit sheet with ExposedDropdownMenuBox & live validation
│       │   ├── PhosphorButton.kt        # CRT-styled button & PhosphorChip badge
│       │   ├── SignalAnalyzerCanvas.kt  # 52-bar animated RMS audio visualizer
│       │   └── TelemetryCard.kt         # Compact monospace metric card
│       └── screens/
│           ├── DashboardScreen.kt       # Telemetry grid (incl. LATENCY ms), analyzer, command list, FAB
│           ├── AudioSettingsScreen.kt   # I2S pins, gain, timeout, min_prob, continuous, status LED, reset/reboot
│           ├── WifiPinoutScreen.kt      # SoftAP & Home Wi-Fi (STA) settings + ESP32-S3 wiring table
│           └── LiveEventsScreen.kt      # Filterable Wi-Fi events feed / USB serial console
└── res/
    ├── drawable/
    │   ├── ic_offvoice_logo.xml         # 24dp waveform-ring emblem (tinted by active CRT accent)
    │   ├── ic_launcher_background.xml   # Adaptive icon dark CRT radial glow + scanlines
    │   ├── ic_launcher_foreground.xml   # Adaptive icon gradient phosphor ring + 5 waveform bars
    │   └── ic_launcher_monochrome.xml   # Solid monochrome layer for Android 13+ themed icons
    ├── mipmap-anydpi-v26/
    │   ├── ic_launcher.xml              # Adaptive launcher icon
    │   └── ic_launcher_round.xml        # Adaptive round launcher icon
    ├── values/strings.xml / colors.xml / themes.xml
    └── xml/usb_device_filter.xml        # Espressif VID 0x303A / PID 0x1001 filter
```

---

## 5. Data Models & Wire Protocols

### Wi-Fi HTTP REST API (`WifiTransport`)

Default base URL: `http://192.168.4.1` (ESP32-S3 SoftAP `VoiceStudio-XXXX`). Home router LAN IPs are also supported and remembered in DataStore.

| Method | Endpoint | Purpose |
|---|---|---|
| `GET` | `/api/status` | Live telemetry (`fw_version`, `listening`, `mic_rms`, `wakenet`, `multinet`, `active_commands`, `last_command`, `last_prob`, `ap_ssid`, `ap_ip`, `sta_ip`, `uptime_s`, `free_heap`, `free_psram`, `reload_errors`) |
| `GET` | `/api/events` | Recent event ring buffer (`ts_ms`, `kind`, `text`, `cmd_id`, `prob`) |
| `GET` | `/api/mic_test` | Runs I2S mic diagnostic & returns `left`/`right` stats, `verdict`, and `hint` |
| `GET` | `/api/config` | Fetches `FullDeviceConfig` (`device_name`, `wifi`, `mic`, `sr`, `commands[]`) |
| `POST` | `/api/config` | Saves `FullDeviceConfig` to NVS & triggers live MultiNet reload; returns `{ ok, reboot_required, error }` |
| `POST` | `/api/test` | Executes a single `ActionConfig` immediately on hardware without saving |
| `POST` | `/api/reset` | Restores default firmware config |
| `POST` | `/api/reboot` | Reboots the ESP32-S3 (needed after Wi-Fi or I2S pin changes) |

> **Important serialization detail:** Both `WifiTransport` and `UsbSerialTransport` configure `Json { ignoreUnknownKeys = true; isLenient = true; coerceInputValues = true; encodeDefaults = true }`. `encodeDefaults = true` is **essential**—otherwise `kotlinx.serialization` omits `"action"` / `"type"` / `"pin"` / `"enabled"` whenever they match Kotlin defaults, causing the ESP32 firmware to reject saves with `"missing action object"`.

### USB Serial-JTAG Protocol (`UsbSerialTransport`)

- Baud rate: `115200` (8N1, DTR/RTS enabled) using `CdcAcmSerialDriver` (plus fallback `ProbeTable` for `0x303A:0x1001`).
- **TX (newline-delimited JSON):**
  - `{"cmd":"get_status"}` → expects `type: "status"`
  - `{"cmd":"get_config"}` → expects `type: "config"`
  - `{"cmd":"set_config","data":{...}}` → expects `type: "config_saved"`
  - `{"cmd":"test_action","action":{...}}` → expects `type: "test_result"`
  - `{"cmd":"mic_test"}` → expects `type: "mic_test"`
  - `{"cmd":"reset_config"}` → expects `type: "reset_ok"`
  - `{"cmd":"reboot"}` → expects `type: "rebooting"`
- **RX framing:** Lines prefixed with `@@VS@@` are parsed as structured JSON responses (or pushed into the event buffer when `type == "event"`); all other lines stream straight into the Live Serial Console (`logStreamFlow`).
- Lazy initialization keeps USB probing off the main thread during app startup, and `pendingResponses` entries are always removed in `finally` on timeout or cancellation.

### Persisted Preferences (`AppPreferences`)

Stored in DataStore file `offvoice_prefs`:
- `connection_mode` (`WIFI` / `USB`, default `WIFI`)
- `device_base_url` (default `http://192.168.4.1`)
- `saved_lan_ips` (string set of previously used URLs)
- `crt_theme` (`GREEN` / `AMBER` / `ICE`, default `GREEN`)

---

## 6. Validation & ESP32-S3 Hardware Safety

Client-side rules in `AppRepository.validateConfig(...)` and `CommandEditorBottomSheet`:

- **Max commands:** `32`
- **GPIO safety:** Valid range `0..48`; **GPIOs `26..37` are blocked** (reserved for internal SPI Flash / Octal PSRAM on ESP32-S3). Status LED allows `-1` to disable.
- **Voice phrases:** `2–63` chars, English letters and spaces only (`^[a-zA-Z ]+$`). Phrases under 3 words show a warning (MultiNet7 scores 3+ word distinct phrases better).
- **Audio & SR bounds:** Mic gain `10–500%`, listen timeout `2000–20000 ms`, `min_prob` `0.05–0.99`.
- **Wi-Fi AP password:** Empty (open) or `>= 8` characters.
- **Action bounds:** `gpio_pulse`/`buzzer` duration `20–10000 ms`, `pwm` `0–100%`, `servo` `0–180°`, `buzzer` freq `100–10000 Hz`, `rgb` `0–255` & `1–64` LEDs.

**Default Wiring Reference (shown in `WifiPinoutScreen`):**
- `INMP441 VDD` → `3.3V`, `GND` → `GND`, `L/R` → `GND` (Left channel)
- `INMP441 BCLK` → `GPIO 4`, `WS` → `GPIO 5`, `SD/DIN` → `GPIO 6`
- `Status WS2812` → `GPIO 48`
- Sample actuators: Light (`GPIO 2`), Fan (`GPIO 15`), Servo (`GPIO 14`), Buzzer (`GPIO 16`)

---

## 7. Performance, Latency & Reliability Engineering

### Android Optimizations
- **Direct Wi-Fi `Network` Binding (`WifiLocalSocketFactory`):** Uses `ConnectivityManager.NetworkCallback` (`TRANSPORT_WIFI`) to bind local/SoftAP sockets (`192.168.x.x`, `10.x.x.x`, `172.16–31.x.x`, `*.local`) directly to the Wi-Fi network so Android/MIUI does not route `192.168.4.1` over mobile data when the ESP32 AP has no internet. Automatically clears stale handles on `ENONET` and evicts pooled connections on Wi-Fi switch.
- **Zero Nagle Delay:** Sets `tcpNoDelay = true` on every created socket so small JSON commands reach ESP32 lwIP immediately.
- **Warm Keep-Alive Pool & Tuned Timeouts:** `ConnectionPool(2, 20, TimeUnit.SECONDS)` with `Proxy.NO_PROXY`. Separate clients share the pool: `commandClient` (`2.5s` connect / `4.5s` read / `retryOnConnectionFailure(true)`), `pollClient` (`2.0s` connect / `2.5s` read / `retryOnConnectionFailure(false)`), `micTestClient` (`8.0s` read).
- **Cancellable Requests & No False Offline Flapping:** Uses `suspendCancellableCoroutine` + `call.enqueue(...)`, rethrows `CancellationException`, and applies **2-failure hysteresis** before showing `OFFLINE`.
- **Tab- & Latency-Aware Polling:** Dashboard `1000ms`, Live Feed `1500ms` (with `/api/events`), Audio/Wi-Fi tabs `2500ms` (status only). Automatically backs off to `2s` (`>250ms`), `3s` (`>800ms`), and `2s → 3s → 4.5s` on consecutive failures, and pauses completely when the app is backgrounded.
- **Smooth UI:** `TopConnectionBar` defers its pulsing alpha read into `graphicsLayer { ... }` (avoiding 120Hz recompositions), and `CommandEditorBottomSheet` uses `ExposedDropdownMenuBox` + `imePadding()` + `focusManager.clearFocus()` (avoiding the Compose bug where `OutlinedTextField(readOnly = true).clickable {}` swallows taps).
- **No Toast Queue Lag:** `MainActivity` cancels any previous `Toast` before showing a new one.

### Companion ESP32-S3 Firmware Fixes (`/home/abhishek/esp-voice-studio/firmware`)
Measured root cause on hardware (`APSTA` mode): when a home router was unreachable, `esp_wifi_connect()` retried every **2.83 seconds**, causing the single 2.4GHz radio to leave SoftAP Channel 1 for continuous scans. Fixed in firmware:
- [`main.c`](file:///home/abhishek/esp-voice-studio/firmware/main/main.c): Disabled Wi-Fi modem sleep (`esp_wifi_set_ps(WIFI_PS_NONE)`), added `esp_timer` exponential STA backoff (`5s → 15s → 30s → 60s`), and paused background STA scans while a SoftAP client is connected (`WIFI_EVENT_AP_STACONNECTED` / `STADISCONNECTED`).
- [`web_server.c`](file:///home/abhishek/esp-voice-studio/firmware/main/web_server.c): Enabled `keep_alive_enable = true` (`idle=10`, `interval=3`, `count=3`), raised `task_priority = 6` (above `sr_feed` at `5` so DSP load does not starve HTTP responses), and set `recv/send_wait_timeout = 5s`.

### Real Measured Latency Improvement (Poco F5 ↔ ESP32-S3 SoftAP `192.168.4.1`)

| Metric | Before Firmware + App Fixes | After Fixes |
|---|---|---|
| Status Success Rate | `52.3%` (`45 OK / 41 FAIL`) | **`100%`** (`25/25` consecutive OK while connected) |
| Median Latency | `733–1043 ms` | **`~27 ms`** |
| Min / Max Latency | `14 ms` / `4442 ms` (timeouts up to `6014 ms`) | **`15 ms` / `39 ms`** |

---

## 8. Build, Test & Debug

### Android App
```bash
# Build debug APK and run unit tests
./gradlew :app:assembleDebug :app:testDebugUnitTest

# Install on connected device without launching
~/Android/Sdk/platform-tools/adb install -r app/build/outputs/apk/debug/app-debug.apk

# Watch live per-request latency & connection logs
~/Android/Sdk/platform-tools/adb logcat -s OffVoiceNet:V
```

### Companion ESP32-S3 Firmware (Optional)
```bash
source /home/abhishek/esp-idf-v5.3.1/export.sh
cd /home/abhishek/esp-voice-studio/firmware
idf.py -p /dev/ttyACM0 build flash
```

---

## 9. Quick Usage Notes & Troubleshooting

- **Staging vs Applying Commands:** Tapping **`Save Command`** inside Add/Edit updates your local list so you can edit multiple commands quickly. Tap **`Save & Apply Live`** on the Dashboard to push the full configuration to the ESP32-S3 and reload MultiNet7.
- **Reboot Required:** Changing Wi-Fi SSID/password or INMP441 mic GPIOs prompts a reboot dialog; command edits and SR thresholds apply live without rebooting.
- **Phone Keeps Disconnecting from SoftAP:** If Android shows *"No internet — switch network?"*, choose **Stay connected**. The app binds `192.168.4.1` directly to Wi-Fi even if Mobile Data stays on.
- **Legacy Icons:** Devices on Android 8.0+ (`minSdk = 26`) always render the adaptive vector icon from `res/mipmap-anydpi-v26/`.
