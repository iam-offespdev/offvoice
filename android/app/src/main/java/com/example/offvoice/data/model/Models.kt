package com.example.offvoice.data.model

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable

@Serializable
data class StatusResponse(
    @SerialName("fw_version") val fwVersion: String = "1.0.0",
    val listening: Boolean = false,
    @SerialName("mic_rms") val micRms: Float = 0f,
    val wakenet: String = "wn9_alexa",
    val multinet: String = "mn7_en",
    @SerialName("active_commands") val activeCommands: Int = 0,
    @SerialName("last_command") val lastCommand: String = "",
    @SerialName("last_prob") val lastProb: Float = 0f,
    @SerialName("ap_ssid") val apSsid: String = "VoiceStudio-A1B2",
    @SerialName("ap_ip") val apIp: String = "192.168.4.1",
    @SerialName("sta_ip") val staIp: String = "",
    @SerialName("uptime_s") val uptimeS: Float = 0f,
    @SerialName("free_heap") val freeHeap: Long = 0L,
    @SerialName("free_psram") val freePsram: Long = 0L,
    @SerialName("espnow_mac") val espnowMac: String = "",
    @SerialName("wifi_channel") val wifiChannel: Int = 1,
    @SerialName("reload_errors") val reloadErrors: List<String> = emptyList()
)

@Serializable
data class EventItem(
    @SerialName("ts_ms") val tsMs: Long = 0L,
    val kind: String = "", // "ready", "reload", "wake", "command", "low_conf", "timeout"
    val text: String = "",
    @SerialName("cmd_id") val cmdId: Int = -1,
    val prob: Float = 0f
)

@Serializable
data class ChannelStats(
    val rms: Float = 0f,
    @SerialName("pcm_min") val pcmMin: Int = 0,
    @SerialName("pcm_max") val pcmMax: Int = 0,
    @SerialName("raw_min") val rawMin: Long = 0L,
    @SerialName("raw_max") val rawMax: Long = 0L,
    @SerialName("zero_pct") val zeroPct: Int = 0
)

@Serializable
data class MicTestResult(
    val bclk: Int = 4,
    val ws: Int = 5,
    val din: Int = 6,
    @SerialName("gain_pct") val gainPct: Int = 200,
    @SerialName("din_pullup_high_pct") val dinPullupHighPct: Int = 0,
    @SerialName("din_pulldown_high_pct") val dinPulldownHighPct: Int = 0,
    val left: ChannelStats = ChannelStats(),
    val right: ChannelStats = ChannelStats(),
    val verdict: String = "OK", // "OK", "NO_SIGNAL", "WRONG_CHANNEL", "CLIPPING", "TOO_QUIET"
    val hint: String = ""
)

val WLED_EFFECT_NAMES = listOf(
    "Solid",
    "Blink",
    "Breathe",
    "Color Wipe",
    "Rainbow",
    "Rainbow Cycle",
    "Theater Chase",
    "Scanner",
    "Comet",
    "Fire 2012",
    "Sparkle",
    "Twinkle",
    "Color Waves",
    "Music: VU Meter",
    "Music: Bass Pulse",
    "Music: Freq Spectrum",
    "Music: Beat Strobe"
)

val ESPNOW_OPS = listOf(
    0 to "OFF",
    1 to "ON",
    2 to "TOGGLE",
    3 to "PULSE",
    4 to "PWM %",
    5 to "SERVO °"
)

@Serializable
data class ActionConfig(
    val type: String = "gpio_high", // gpio_high, gpio_low, gpio_toggle, gpio_pulse, pwm, servo, buzzer, rgb, wled, espnow, log_only
    val pin: Int = 2,
    val value: Int = 100, // pwm 0..100, or wled brightness 0..255 (0 = power off)
    val angle: Int = 0,
    @SerialName("freq_hz") val freqHz: Int = 2000,
    @SerialName("duration_ms") val durationMs: Int = 200,
    val r: Int = 0,
    val g: Int = 0,
    val b: Int = 0,
    @SerialName("num_leds") val numLeds: Int = 1, // 0 = use strip default for wled
    val effect: Int = 0,
    val speed: Int = 128,
    val intensity: Int = 128,
    @SerialName("music_sync") val musicSync: Boolean = false,
    val op: Int = 1, // espnow: 0=off, 1=on, 2=toggle, 3=pulse, 4=pwm, 5=servo
    @SerialName("node_id") val nodeId: Int = 0, // 0 = broadcast ALL, 1..N = named node
    val mac: String = "" // optional explicit MAC override
)

@Serializable
data class NodeChannelConfig(
    val pin: Int = 4,
    @SerialName("btn_pin") val btnPin: Int = -1,
    @SerialName("timer_s") val timerS: Int = 0,
    val label: String = "Light"
)

@Serializable
data class NodeConfig(
    val id: Int = 1,
    val name: String = "Room 1",
    val mac: String = "",
    val board: String = "esp32s3",
    @SerialName("default_pin") val defaultPin: Int = 4,
    @SerialName("active_low") val activeLow: Boolean = false,
    @SerialName("boot_mode") val bootMode: Int = 0,
    @SerialName("master_btn_pin") val masterBtnPin: Int = -1,
    val channels: List<NodeChannelConfig> = listOf(
        NodeChannelConfig(pin = 4, btnPin = 13, label = "Light"),
        NodeChannelConfig(pin = 5, btnPin = 14, label = "Fan")
    )
)

@Serializable
data class SceneConfig(
    val id: Int = 1,
    val name: String = "Good Night",
    val steps: List<SceneStepConfig> = emptyList()
)

@Serializable
data class SceneStepConfig(
    @SerialName("node_id") val nodeId: Int = 1,
    val pin: Int = 4,
    val op: Int = 0,
    @SerialName("val") val value: Int = 0,
    val dur: Int = 200
)

@Serializable
data class NodeLiveStatus(
    val id: Int = 0,
    val name: String = "",
    val mac: String = "",
    @SerialName("live_mac") val liveMac: String = "",
    @SerialName("default_pin") val defaultPin: Int = 2,
    @SerialName("active_low") val activeLow: Boolean = false,
    val online: Boolean = false,
    val rssi: Int = 0,
    @SerialName("last_seen_s") val lastSeenS: Int = -1,
    @SerialName("state_mask") val stateMask: Int = 0,
    val board: String = "esp32s3",
    @SerialName("boot_mode") val bootMode: Int = 0,
    @SerialName("master_btn_pin") val masterBtnPin: Int = -1
)

@Serializable
data class NodesResponse(
    @SerialName("hub_mac") val hubMac: String = "",
    val channel: Int = 1,
    val nodes: List<NodeLiveStatus> = emptyList(),
    val discovered: List<NodeLiveStatus> = emptyList()
)

@Serializable
data class AudioBands(
    val vol: Int = 0,
    val bass: Int = 0,
    val mid: Int = 0,
    val treble: Int = 0
)

@Serializable
data class LedConfig(
    val pin: Int = 48,
    @SerialName("num_leds") val numLeds: Int = 1,
    val brightness: Int = 140,
    val effect: Int = 5,
    val speed: Int = 128,
    val intensity: Int = 128,
    val r: Int = 0,
    val g: Int = 255,
    val b: Int = 136,
    @SerialName("music_sync") val musicSync: Boolean = false,
    @SerialName("music_gain") val musicGain: Int = 100
)

@Serializable
data class LedState(
    val power: Boolean = false,
    val pin: Int = 48,
    @SerialName("num_leds") val numLeds: Int = 1,
    val brightness: Int = 140,
    val effect: Int = 5,
    @SerialName("effect_name") val effectName: String = "Rainbow Cycle",
    val speed: Int = 128,
    val intensity: Int = 128,
    val r: Int = 0,
    val g: Int = 255,
    val b: Int = 136,
    val r2: Int = 0,
    val g2: Int = 0,
    val b2: Int = 255,
    @SerialName("music_sync") val musicSync: Boolean = false,
    @SerialName("music_gain") val musicGain: Int = 100,
    val audio: AudioBands = AudioBands(),
    val effects: List<String> = emptyList()
) {
    fun toUpdateRequest(): LedUpdateRequest = LedUpdateRequest(
        power = power,
        pin = pin,
        numLeds = numLeds,
        brightness = brightness,
        effect = effect,
        speed = speed,
        intensity = intensity,
        r = r,
        g = g,
        b = b,
        r2 = r2,
        g2 = g2,
        b2 = b2,
        musicSync = musicSync,
        musicGain = musicGain
    )

    fun toLedConfig(): LedConfig = LedConfig(
        pin = pin,
        numLeds = numLeds,
        brightness = brightness,
        effect = effect,
        speed = speed,
        intensity = intensity,
        r = r,
        g = g,
        b = b,
        musicSync = musicSync,
        musicGain = musicGain
    )
}

@Serializable
data class LedUpdateRequest(
    val power: Boolean = false,
    val pin: Int = 48,
    @SerialName("num_leds") val numLeds: Int = 1,
    val brightness: Int = 140,
    val effect: Int = 5,
    val speed: Int = 128,
    val intensity: Int = 128,
    val r: Int = 0,
    val g: Int = 255,
    val b: Int = 136,
    val r2: Int = 0,
    val g2: Int = 0,
    val b2: Int = 255,
    @SerialName("music_sync") val musicSync: Boolean = false,
    @SerialName("music_gain") val musicGain: Int = 100
)

@Serializable
data class CommandItem(
    val id: Int = 1,
    val phrase: String = "",
    val enabled: Boolean = true,
    val action: ActionConfig = ActionConfig()
)

@Serializable
data class WifiConfig(
    @SerialName("ap_ssid") val apSsid: String = "VoiceStudio-A1B2",
    @SerialName("ap_pass") val apPass: String = "voicestudio",
    @SerialName("sta_ssid") val staSsid: String = "",
    @SerialName("sta_pass") val staPass: String = ""
)

@Serializable
data class MicConfig(
    val bclk: Int = 4,
    val ws: Int = 5,
    val din: Int = 6,
    @SerialName("gain_pct") val gainPct: Int = 200
)

@Serializable
data class SrConfig(
    @SerialName("listen_timeout_ms") val listenTimeoutMs: Int = 6000,
    @SerialName("min_prob") val minProb: Float = 0.20f,
    val continuous: Boolean = true,
    @SerialName("wake_mode") val wakeMode: Int = 0,
    @SerialName("status_led_pin") val statusLedPin: Int = 48,
    @SerialName("status_led_type") val statusLedType: String = "ws2812", // ws2812, gpio, none
    @SerialName("buzzer_pin") val buzzerPin: Int = -1,
    @SerialName("chime_enabled") val chimeEnabled: Boolean = false
)

@Serializable
data class FeedbackConfig(
    @SerialName("rgb_en") val rgbEn: Boolean = true,
    @SerialName("rgb_pin") val rgbPin: Int = 48,
    @SerialName("wake_color") val wakeColor: String = "#00E5FF",
    @SerialName("listen_color") val listenColor: String = "#0055FF",
    @SerialName("ok_color") val okColor: String = "#00FF66",
    @SerialName("err_color") val errColor: String = "#FF2233",
    @SerialName("timeout_color") val timeoutColor: String = "#FF8800",
    @SerialName("gpio_en") val gpioEn: Boolean = false,
    @SerialName("gpio_pin") val gpioPin: Int = -1,
    @SerialName("pin_wake") val pinWake: Int = -1,
    @SerialName("pin_listen") val pinListen: Int = -1,
    @SerialName("pin_ok") val pinOk: Int = -1,
    @SerialName("buzzer_en") val buzzerEn: Boolean = false,
    @SerialName("buzzer_pin") val buzzerPin: Int = -1,
    @SerialName("chime_wake") val chimeWake: Boolean = true,
    @SerialName("chime_ok") val chimeOk: Boolean = true,
    @SerialName("chime_err") val chimeErr: Boolean = true,
    @SerialName("chime_timeout") val chimeTimeout: Boolean = false,
    @SerialName("wake_hz") val wakeHz: Int = 1950,
    @SerialName("ok_hz") val okHz: Int = 2200,
    @SerialName("err_hz") val errHz: Int = 620,
    @SerialName("timeout_hz") val timeoutHz: Int = 900,
    @SerialName("night_mode") val nightMode: Boolean = false
)

@Serializable
data class FullDeviceConfig(
    @SerialName("device_name") val deviceName: String = "Voice Studio S3",
    val wifi: WifiConfig = WifiConfig(),
    val mic: MicConfig = MicConfig(),
    val sr: SrConfig = SrConfig(),
    val fb: FeedbackConfig = FeedbackConfig(),
    val led: LedConfig = LedConfig(),
    val nodes: List<NodeConfig> = emptyList(),
    val scenes: List<SceneConfig> = emptyList(),
    val commands: List<CommandItem> = emptyList()
)

@Serializable
data class GenericOkResponse(
    val ok: Boolean = false,
    @SerialName("reboot_required") val rebootRequired: Boolean = false,
    val rebooting: Boolean = false,
    val error: String? = null
)

@Serializable
data class SpeakerStatus(
    val enrolled: Boolean = false,
    val samples: Int = 0,
    @SerialName("target_samples") val targetSamples: Int = 5,
    val mode: Int = 0, // 0=Off(Guest), 1=Medium, 2=Strict
    val threshold: Float = 0f,
    @SerialName("auto_learn") val autoLearn: Boolean = true,
    val locked: Boolean = false,
    @SerialName("adapt_count") val adaptCount: Int = 0,
    @SerialName("last_score") val lastScore: Float = 0f,
    @SerialName("last_ok") val lastOk: Boolean = true,
    val enrolling: Boolean = false
)

enum class ConnectionMode {
    WIFI,
    USB
}

enum class CrtTheme {
    GREEN,
    AMBER,
    ICE,
    LIGHT
}
