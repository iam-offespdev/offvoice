package com.example.offvoice.data.model

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable

@Serializable
data class StatusResponse(
    @SerialName("fw_version") val fwVersion: String = "1.0.0",
    val listening: Boolean = false,
    @SerialName("mic_rms") val micRms: Float = 0f,
    val wakenet: String = "wn9_hiesp",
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

@Serializable
data class ActionConfig(
    val type: String = "gpio_high", // gpio_high, gpio_low, gpio_toggle, gpio_pulse, pwm, servo, buzzer, rgb, log_only
    val pin: Int = 2,
    val value: Int = 100,
    val angle: Int = 0,
    @SerialName("freq_hz") val freqHz: Int = 2000,
    @SerialName("duration_ms") val durationMs: Int = 200,
    val r: Int = 0,
    val g: Int = 0,
    val b: Int = 0,
    @SerialName("num_leds") val numLeds: Int = 1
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
    @SerialName("status_led_pin") val statusLedPin: Int = 48,
    @SerialName("status_led_type") val statusLedType: String = "ws2812" // ws2812, gpio, none
)

@Serializable
data class FullDeviceConfig(
    @SerialName("device_name") val deviceName: String = "Voice Studio S3",
    val wifi: WifiConfig = WifiConfig(),
    val mic: MicConfig = MicConfig(),
    val sr: SrConfig = SrConfig(),
    val commands: List<CommandItem> = emptyList()
)

@Serializable
data class GenericOkResponse(
    val ok: Boolean = false,
    @SerialName("reboot_required") val rebootRequired: Boolean = false,
    val rebooting: Boolean = false,
    val error: String? = null
)

enum class ConnectionMode {
    WIFI,
    USB
}

enum class CrtTheme {
    GREEN,
    AMBER,
    ICE
}
