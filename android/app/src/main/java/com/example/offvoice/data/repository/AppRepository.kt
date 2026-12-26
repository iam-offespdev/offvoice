package com.example.offvoice.data.repository

import android.content.Context
import com.example.offvoice.data.model.*
import com.example.offvoice.data.pref.AppPreferences
import com.example.offvoice.data.transport.DeviceTransport
import com.example.offvoice.data.transport.UsbSerialTransport
import com.example.offvoice.data.transport.WifiTransport
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.ExperimentalCoroutinesApi
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.flow.*
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withTimeoutOrNull
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicInteger

data class ValidationResult(
    val isValid: Boolean,
    val errors: List<String> = emptyList(),
    val warnings: List<String> = emptyList()
)

@OptIn(ExperimentalCoroutinesApi::class)
class AppRepository(
    private val context: Context,
    val preferences: AppPreferences
) {
    companion object {
        private const val DASHBOARD_STATUS_POLL_MS = 400L
        private const val WLED_TAB_POLL_MS = 500L
        private const val EVENTS_TAB_POLL_MS = 1200L
        private const val BACKGROUND_TAB_STATUS_POLL_MS = 2500L
        private const val POLL_PREEMPT_GRACE_MS = 400L
    }

    private val scope = CoroutineScope(Dispatchers.IO + SupervisorJob())
    private val actionMutex = Mutex()
    private val prefsReady = CompletableDeferred<Unit>()
    private val urlExplicitlySet = AtomicBoolean(false)
    private val modeExplicitlySet = AtomicBoolean(false)
    private val isAppForeground = AtomicBoolean(true)
    private val activeUserOps = AtomicInteger(0)
    private val pollWakeChannel = Channel<Unit>(Channel.CONFLATED)

    @Volatile
    private var currentMode: ConnectionMode = ConnectionMode.WIFI

    @Volatile
    private var currentTab: String = "dashboard"

    @Volatile
    private var currentBaseUrl: String = "http://192.168.4.1"

    @Volatile
    private var activePollJob: Job? = null

    @Volatile
    private var consecutiveFailures: Int = 0

    @Volatile
    private var lastEventsPollMs: Long = 0L

    @Volatile
    private var lastLedPollMs: Long = 0L

    @Volatile
    private var lastNodesPollMs: Long = 0L

    val wifiTransport = WifiTransport(context) { currentBaseUrl }
    val usbTransport = UsbSerialTransport(context)

    val connectionModeFlow: StateFlow<ConnectionMode> = preferences.connectionModeFlow
        .onEach { mode ->
            if (!modeExplicitlySet.get()) currentMode = mode
        }
        .stateIn(scope, SharingStarted.Eagerly, ConnectionMode.WIFI)

    val deviceBaseUrlFlow: StateFlow<String> = preferences.deviceBaseUrlFlow
        .onEach { url ->
            if (!urlExplicitlySet.get()) currentBaseUrl = url
        }
        .stateIn(scope, SharingStarted.Eagerly, "http://192.168.4.1")

    val crtThemeFlow: StateFlow<CrtTheme> = preferences.crtThemeFlow
        .stateIn(scope, SharingStarted.Eagerly, CrtTheme.LIGHT)

    val savedLanIpsFlow: StateFlow<Set<String>> = preferences.savedLanIpsFlow
        .stateIn(scope, SharingStarted.Eagerly, setOf("http://192.168.4.1"))

    val activeTransport: StateFlow<DeviceTransport> = connectionModeFlow.map { mode ->
        if (mode == ConnectionMode.USB) usbTransport else wifiTransport
    }.stateIn(scope, SharingStarted.Eagerly, wifiTransport)

    val isConnectedFlow: StateFlow<Boolean> = activeTransport.flatMapLatest { transport ->
        transport.connectionState
    }.stateIn(scope, SharingStarted.Eagerly, false)

    val lastLatencyMsFlow: StateFlow<Long?> = activeTransport.flatMapLatest { transport ->
        when (transport) {
            is WifiTransport -> transport.lastLatencyMs
            is UsbSerialTransport -> transport.lastLatencyMs
            else -> flowOf(null)
        }
    }.stateIn(scope, SharingStarted.Eagerly, null)

    val logStreamFlow: Flow<String> = activeTransport.flatMapLatest { transport ->
        transport.logStream
    }

    private val _statusState = MutableStateFlow<StatusResponse?>(null)
    val statusState: StateFlow<StatusResponse?> = _statusState.asStateFlow()

    private val _configState = MutableStateFlow<FullDeviceConfig?>(null)
    val configState: StateFlow<FullDeviceConfig?> = _configState.asStateFlow()

    private val _configLoadVersion = MutableStateFlow(0)
    val configLoadVersion: StateFlow<Int> = _configLoadVersion.asStateFlow()

    private val _ledState = MutableStateFlow<LedState?>(null)
    val ledState: StateFlow<LedState?> = _ledState.asStateFlow()

    private val _ledLoadVersion = MutableStateFlow(0)
    val ledLoadVersion: StateFlow<Int> = _ledLoadVersion.asStateFlow()

    private val _nodesResponse = MutableStateFlow<NodesResponse?>(null)
    val nodesResponse: StateFlow<NodesResponse?> = _nodesResponse.asStateFlow()

    private val _speakerStatus = MutableStateFlow<SpeakerStatus?>(null)
    val speakerStatus: StateFlow<SpeakerStatus?> = _speakerStatus.asStateFlow()

    private val _eventsState = MutableStateFlow<List<EventItem>>(emptyList())
    val eventsState: StateFlow<List<EventItem>> = _eventsState.asStateFlow()

    private val _micTestState = MutableStateFlow<MicTestResult?>(null)
    val micTestState: StateFlow<MicTestResult?> = _micTestState.asStateFlow()

    private val _isPollingPaused = MutableStateFlow(false)
    val isPollingPaused: StateFlow<Boolean> = _isPollingPaused.asStateFlow()

    private val _isMicTestRunning = MutableStateFlow(false)
    val isMicTestRunning: StateFlow<Boolean> = _isMicTestRunning.asStateFlow()

    init {
        // Hydrate persisted transport settings before firing the first request
        scope.launch {
            val savedMode = preferences.connectionModeFlow.first()
            val savedUrl = preferences.deviceBaseUrlFlow.first()
            if (!modeExplicitlySet.get()) currentMode = savedMode
            if (!urlExplicitlySet.get()) currentBaseUrl = savedUrl
            prefsReady.complete(Unit)
        }

        // Single adaptive polling loop prevents internal poll contention and lets user actions preempt stalls
        scope.launch {
            prefsReady.await()
            while (isActive) {
                if (!isAppForeground.get() || activeUserOps.get() > 0) {
                    pollWakeChannel.receive()
                    continue
                }

                val modeSnapshot = currentMode
                val transport = transportForMode(modeSnapshot)

                val pollJob = scope.launch {
                    runSinglePoll(modeSnapshot, transport)
                }
                activePollJob = pollJob
                pollJob.join()
                if (activePollJob === pollJob) {
                    activePollJob = null
                }

                if (activeUserOps.get() > 0 || !isAppForeground.get()) {
                    continue
                }

                val latencyMs = lastLatencyMsFlow.value ?: 0L
                val delayMs = when {
                    consecutiveFailures == 1 -> 2000L
                    consecutiveFailures == 2 -> 3000L
                    consecutiveFailures >= 3 -> 4500L
                    latencyMs > 800L -> 3000L
                    latencyMs > 250L -> 2000L
                    currentTab == "dashboard" -> DASHBOARD_STATUS_POLL_MS
                    currentTab == "wled" -> WLED_TAB_POLL_MS
                    currentTab == "events" -> EVENTS_TAB_POLL_MS
                    else -> BACKGROUND_TAB_STATUS_POLL_MS
                }
                withTimeoutOrNull(delayMs) {
                    pollWakeChannel.receive()
                }
            }
        }
    }

    private fun transportForMode(mode: ConnectionMode): DeviceTransport =
        if (mode == ConnectionMode.USB) usbTransport else wifiTransport

    private fun sanitizeUrl(input: String): String {
        var trimmed = input.trim()
        if (!trimmed.startsWith("http://") && !trimmed.startsWith("https://")) {
            trimmed = "http://$trimmed"
        }
        return trimmed.removeSuffix("/")
    }

    private fun wakePollLoop() {
        pollWakeChannel.trySend(Unit)
    }

    private suspend fun runSinglePoll(mode: ConnectionMode, transport: DeviceTransport) {
        if (activeUserOps.get() > 0 || !isAppForeground.get()) return
        actionMutex.withLock {
            if (activeUserOps.get() > 0 || !isAppForeground.get() || mode != currentMode) return
            val statusRes = transport.getStatus()
            val connected = statusRes.isSuccess
            statusRes.onSuccess { status ->
                _statusState.value = status
                consecutiveFailures = 0
            }.onFailure {
                consecutiveFailures = (consecutiveFailures + 1).coerceAtMost(4)
            }

            // Auto-hydrate config on the warm socket if initial startup fetch failed
            if (connected && _configState.value == null && activeUserOps.get() == 0 && isAppForeground.get()) {
                transport.getConfig().onSuccess { cfg ->
                    _configState.value = cfg
                    _configLoadVersion.value++
                }
            }

            if (connected && currentTab == "wled" &&
                activeUserOps.get() == 0 && isAppForeground.get()
            ) {
                val now = System.currentTimeMillis()
                val interval = if (mode == ConnectionMode.USB) 400L else WLED_TAB_POLL_MS
                if (now - lastLedPollMs >= interval) {
                    lastLedPollMs = now
                    transport.getLedState().onSuccess { led ->
                        _ledState.value = led
                    }
                }
            }

            if (connected && currentTab == "nodes" &&
                activeUserOps.get() == 0 && isAppForeground.get()
            ) {
                val now = System.currentTimeMillis()
                if (now - lastNodesPollMs >= 2000L) {
                    lastNodesPollMs = now
                    transport.getNodes().onSuccess { nr ->
                        _nodesResponse.value = nr
                    }
                }
            }

            if (connected && currentTab == "events" &&
                activeUserOps.get() == 0 && isAppForeground.get()
            ) {
                val now = System.currentTimeMillis()
                val interval = if (mode == ConnectionMode.USB) 500L else EVENTS_TAB_POLL_MS
                if (now - lastEventsPollMs >= interval) {
                    lastEventsPollMs = now
                    transport.getEvents().onSuccess { events ->
                        _eventsState.value = events
                    }
                }
            }
        }
    }

    // Prioritizes user-initiated commands ahead of background polling.
    // Healthy polls get a short grace window to avoid RST-flooding single-threaded ESP32 HTTP servers;
    // already-failing polls are cancelled immediately.
    private suspend fun <T> runUserCommand(block: suspend (DeviceTransport) -> T): T {
        prefsReady.await()
        if (activeUserOps.incrementAndGet() == 1) {
            _isPollingPaused.value = true
        }
        val inFlightPoll = activePollJob
        if (inFlightPoll != null && inFlightPoll.isActive) {
            if (consecutiveFailures > 0) {
                inFlightPoll.cancel()
            } else {
                val finished = withTimeoutOrNull(POLL_PREEMPT_GRACE_MS) {
                    inFlightPoll.join()
                }
                if (finished == null) {
                    inFlightPoll.cancel()
                }
            }
        }
        return try {
            actionMutex.withLock {
                block(transportForMode(currentMode))
            }
        } finally {
            if (activeUserOps.decrementAndGet() == 0) {
                _isPollingPaused.value = false
            }
            wakePollLoop()
        }
    }

    fun setActiveTab(route: String) {
        if (currentTab != route) {
            currentTab = route
            if (route == "events") {
                lastEventsPollMs = 0L
            } else if (route == "wled") {
                lastLedPollMs = 0L
            } else if (route == "nodes") {
                lastNodesPollMs = 0L
            }
            wakePollLoop()
        }
    }

    fun release() {
        activePollJob?.cancel()
        wifiTransport.release()
        usbTransport.disconnect()
    }

    fun setAppForeground(foreground: Boolean) {
        val changed = isAppForeground.getAndSet(foreground) != foreground
        if (foreground && changed) {
            consecutiveFailures = 0
            wakePollLoop()
        } else if (!foreground) {
            activePollJob?.cancel()
        }
    }

    suspend fun setConnectionMode(mode: ConnectionMode) {
        modeExplicitlySet.set(true)
        currentMode = mode
        consecutiveFailures = 0
        lastEventsPollMs = 0L
        activePollJob?.cancel()
        if (mode == ConnectionMode.WIFI) {
            scope.launch { usbTransport.disconnect() }
        }
        wakePollLoop()
        preferences.setConnectionMode(mode)
    }

    suspend fun setDeviceBaseUrl(url: String) {
        val sanitized = sanitizeUrl(url)
        urlExplicitlySet.set(true)
        currentBaseUrl = sanitized
        consecutiveFailures = 0
        lastEventsPollMs = 0L
        activePollJob?.cancel()
        wakePollLoop()
        preferences.setDeviceBaseUrl(sanitized)
    }

    suspend fun setCrtTheme(theme: CrtTheme) {
        preferences.setCrtTheme(theme)
    }

    suspend fun fetchStatus() {
        prefsReady.await()
        if (activeUserOps.get() > 0) return
        val modeSnapshot = currentMode
        runSinglePoll(modeSnapshot, transportForMode(modeSnapshot))
    }

    suspend fun fetchEvents() {
        prefsReady.await()
        if (activeUserOps.get() > 0) return
        actionMutex.withLock {
            if (activeUserOps.get() > 0) return
            transportForMode(currentMode).getEvents().onSuccess { events ->
                _eventsState.value = events
            }
        }
    }

    suspend fun fetchNodes(): Result<NodesResponse> = runUserCommand { transport ->
        transport.getNodes().onSuccess { nr ->
            _nodesResponse.value = nr
            consecutiveFailures = 0
        }
    }

    suspend fun fetchSpeaker(): Result<SpeakerStatus> = runUserCommand { transport ->
        transport.getSpeaker().onSuccess { sp -> _speakerStatus.value = sp }
    }

    suspend fun updateSpeaker(mode: Int, autoLearn: Boolean, locked: Boolean): Result<GenericOkResponse> = runUserCommand { transport ->
        transport.setSpeaker(mode, autoLearn, locked).also {
            if (it.isSuccess) transport.getSpeaker().onSuccess { sp -> _speakerStatus.value = sp }
        }
    }

    suspend fun enrollSpeaker(): Result<GenericOkResponse> = runUserCommand { transport ->
        transport.startSpeakerEnroll()
    }

    suspend fun resetSpeaker(): Result<GenericOkResponse> = runUserCommand { transport ->
        transport.resetSpeaker().also {
            if (it.isSuccess) transport.getSpeaker().onSuccess { sp -> _speakerStatus.value = sp }
        }
    }

    suspend fun fetchConfig(): Result<FullDeviceConfig> = runUserCommand { transport ->
        transport.getConfig().onSuccess { cfg ->
            _configState.value = cfg
            _configLoadVersion.value++
            consecutiveFailures = 0
        }
    }

    suspend fun fetchLedState(): Result<LedState> = runUserCommand { transport ->
        transport.getLedState().onSuccess { led ->
            _ledState.value = led
            _ledLoadVersion.value++
            consecutiveFailures = 0
        }
    }

    suspend fun applyLedState(update: LedUpdateRequest): Result<GenericOkResponse> {
        if (update.pin in 26..37 || update.pin !in 0..48) {
            return Result.failure(IllegalArgumentException("LED strip GPIO ${update.pin} is invalid or reserved (26..37)."))
        }
        if (update.numLeds !in 1..300) {
            return Result.failure(IllegalArgumentException("LED count must be between 1 and 300."))
        }
        return runUserCommand { transport ->
            transport.setLedState(update).onSuccess { res ->
                if (res.ok) {
                    val current = _ledState.value ?: LedState()
                    val fxName = WLED_EFFECT_NAMES.getOrElse(update.effect) { current.effectName }
                    _ledState.value = current.copy(
                        power = update.power,
                        pin = update.pin,
                        numLeds = update.numLeds,
                        brightness = update.brightness,
                        effect = update.effect,
                        effectName = fxName,
                        speed = update.speed,
                        intensity = update.intensity,
                        r = update.r,
                        g = update.g,
                        b = update.b,
                        r2 = update.r2,
                        g2 = update.g2,
                        b2 = update.b2,
                        musicSync = update.musicSync,
                        musicGain = update.musicGain
                    )
                    consecutiveFailures = 0
                }
            }
        }
    }

    suspend fun runMicTest(): Result<MicTestResult> {
        _micTestState.value = null
        _isMicTestRunning.value = true
        return try {
            runUserCommand { transport ->
                transport.getMicTest().onSuccess { micRes ->
                    _micTestState.value = micRes
                    consecutiveFailures = 0
                }
            }
        } finally {
            _isMicTestRunning.value = false
        }
    }

    suspend fun saveConfig(config: FullDeviceConfig): Result<GenericOkResponse> {
        val valRes = validateConfig(config)
        if (!valRes.isValid) {
            return Result.failure(IllegalArgumentException(valRes.errors.joinToString("\n")))
        }

        return runUserCommand { transport ->
            transport.saveConfig(config).onSuccess { res ->
                if (res.ok) {
                    _configState.value = config
                    consecutiveFailures = 0
                }
            }
        }
    }

    suspend fun testAction(action: ActionConfig): Result<GenericOkResponse> =
        runUserCommand { transport ->
            transport.testAction(action).onSuccess {
                consecutiveFailures = 0
            }
        }

    suspend fun resetConfig(): Result<GenericOkResponse> = runUserCommand { transport ->
        transport.resetConfig().onSuccess { res ->
            if (res.ok) {
                consecutiveFailures = 0
                transport.getConfig().onSuccess { cfg ->
                    _configState.value = cfg
                    _configLoadVersion.value++
                }
            }
        }
    }

    fun clearEvents() {
        _eventsState.value = emptyList()
        usbTransport.clearEvents()
    }

    suspend fun rebootDevice(): Result<GenericOkResponse> = runUserCommand { transport ->
        transport.rebootDevice().onSuccess {
            consecutiveFailures = 0
        }
    }

    // Client-side Validation Rules
    fun validateConfig(config: FullDeviceConfig): ValidationResult {
        val errors = mutableListOf<String>()
        val warnings = mutableListOf<String>()

        if (config.commands.size > 80) {
            errors.add("Maximum commands allowed is 80 (found ${config.commands.size}).")
        }

        // Validate GPIO safety
        fun validateGpioPin(pin: Int, label: String, allowDisabled: Boolean = false) {
            if (allowDisabled && pin == -1) return
            if (pin in 26..37) {
                errors.add("$label: GPIO $pin is RESERVED for Flash/PSRAM on ESP32-S3! Use a free pin.")
            } else if (pin !in 0..48) {
                errors.add("$label: GPIO $pin is outside valid range (0..48).")
            }
        }

        // Validate Mic Pins
        validateGpioPin(config.mic.bclk, "Mic BCLK")
        validateGpioPin(config.mic.ws, "Mic WS")
        validateGpioPin(config.mic.din, "Mic DIN")

        if (config.mic.gainPct !in 10..500) {
            errors.add("Mic Gain must be between 10% and 500%.")
        }

        // Validate SR Config
        validateGpioPin(config.sr.statusLedPin, "Status LED Pin", allowDisabled = true)
        if (config.sr.listenTimeoutMs !in 2000..20000) {
            errors.add("Listen Timeout must be between 2000 ms and 20000 ms.")
        }
        if (config.sr.minProb !in 0.05f..0.99f) {
            errors.add("Min Confidence (min_prob) must be between 0.05 and 0.99.")
        }

        // Validate Wi-Fi Config
        if (config.wifi.apPass.isNotEmpty() && config.wifi.apPass.length < 8) {
            errors.add("Wi-Fi AP password must be empty (open) or at least 8 characters.")
        }

        // Validate ESP-NOW Nodes (board-aware GPIO conflicts & reserved flash/PSRAM pins)
        config.nodes.forEach { nd ->
            val bd = nd.board.ifBlank { "esp32s3" }
            val maxPin = when (bd) {
                "esp8266" -> 16
                "esp32c3" -> 21
                "esp32" -> 39
                else -> 48
            }
            fun isReserved(p: Int): Boolean = when (bd) {
                "esp32", "esp8266" -> p in 6..11
                "esp32c3" -> p in 12..17
                else -> p in 26..37
            }
            val usedPins = mutableMapOf<Int, String>()
            val chs = if (nd.channels.isNotEmpty()) nd.channels else listOf(com.example.offvoice.data.model.NodeChannelConfig(pin = nd.defaultPin))
            chs.forEachIndexed { idx, ch ->
                val chNum = idx + 1
                if (ch.pin !in 0..maxPin || isReserved(ch.pin) || (bd == "esp32" && ch.pin in 34..39)) {
                    errors.add("Node '${nd.name}' CH$chNum: invalid/reserved relay GPIO ${ch.pin} for $bd.")
                } else {
                    val prev = usedPins.put(ch.pin, "CH$chNum Relay")
                    if (prev != null) errors.add("Node '${nd.name}': GPIO conflict on ${ch.pin} ($prev & CH$chNum Relay).")
                }
                if (ch.btnPin != -1) {
                    if (ch.btnPin !in 0..maxPin || isReserved(ch.btnPin)) {
                        errors.add("Node '${nd.name}' CH$chNum: invalid/reserved button GPIO ${ch.btnPin} for $bd.")
                    } else {
                        val prev = usedPins.put(ch.btnPin, "CH$chNum Button")
                        if (prev != null) errors.add("Node '${nd.name}': GPIO conflict on ${ch.btnPin} ($prev & CH$chNum Button).")
                    }
                }
            }
            if (nd.masterBtnPin != -1) {
                if (nd.masterBtnPin !in 0..maxPin || isReserved(nd.masterBtnPin)) {
                    errors.add("Node '${nd.name}': invalid/reserved master button GPIO ${nd.masterBtnPin} for $bd.")
                } else {
                    val prev = usedPins.put(nd.masterBtnPin, "Master Btn")
                    if (prev != null) errors.add("Node '${nd.name}': GPIO conflict on ${nd.masterBtnPin} ($prev & Master Btn).")
                }
            }
        }

        // Validate WLED Strip Config
        validateGpioPin(config.led.pin, "WLED Strip GPIO")
        if (config.led.numLeds !in 1..300) {
            errors.add("WLED LED count must be between 1 and 300.")
        }
        if (config.led.brightness !in 0..255 || config.led.speed !in 0..255 || config.led.intensity !in 0..255) {
            errors.add("WLED brightness, speed, and intensity must be 0..255.")
        }
        if (config.led.effect !in 0 until WLED_EFFECT_NAMES.size) {
            errors.add("WLED effect ID must be 0..${WLED_EFFECT_NAMES.lastIndex}.")
        }
        if (config.led.r !in 0..255 || config.led.g !in 0..255 || config.led.b !in 0..255) {
            errors.add("WLED primary color RGB values must be 0..255.")
        }
        if (config.led.musicGain !in 10..400) {
            errors.add("WLED music gain must be between 10% and 400%.")
        }

        // Validate Commands
        config.commands.forEachIndexed { idx, cmd ->
            val num = idx + 1
            val trimmedPhrase = cmd.phrase.trim()
            if (trimmedPhrase.length !in 2..63) {
                errors.add("Command #$num phrase must be between 2 and 63 characters.")
            }
            if (!trimmedPhrase.matches(Regex("^[a-zA-Z ]+$"))) {
                errors.add("Command #$num phrase '${cmd.phrase}' contains invalid characters. Use English letters and spaces only.")
            } else {
                val wordCount = trimmedPhrase.split("\\s+".toRegex()).size
                if (wordCount < 3) {
                    warnings.add("Command #$num phrase '$trimmedPhrase' has only $wordCount word(s). 3+ word distinct phrases score higher on MultiNet7!")
                }
            }

            // Validate Action
            val act = cmd.action
            if (act.type != "log_only" && act.type != "espnow") {
                validateGpioPin(act.pin, "Command #$num (${cmd.phrase}) Action Pin", allowDisabled = (act.type == "wled"))
            }

            when (act.type) {
                "gpio_pulse" -> {
                    if (act.durationMs !in 20..10000) {
                        errors.add("Command #$num pulse duration must be 20..10000 ms.")
                    }
                }
                "pwm" -> {
                    if (act.value !in 0..100) {
                        errors.add("Command #$num PWM value must be 0..100%.")
                    }
                }
                "servo" -> {
                    if (act.angle !in 0..180) {
                        errors.add("Command #$num Servo angle must be 0..180 degrees.")
                    }
                }
                "buzzer" -> {
                    if (act.freqHz !in 100..10000) {
                        errors.add("Command #$num Buzzer frequency must be 100..10000 Hz.")
                    }
                    if (act.durationMs !in 20..10000) {
                        errors.add("Command #$num Buzzer duration must be 20..10000 ms.")
                    }
                }
                "rgb" -> {
                    if (act.r !in 0..255 || act.g !in 0..255 || act.b !in 0..255) {
                        errors.add("Command #$num RGB values must be 0..255.")
                    }
                    if (act.numLeds !in 1..64) {
                        errors.add("Command #$num Num LEDs must be 1..64.")
                    }
                }
                "wled" -> {
                    if (act.value !in 0..255) {
                        errors.add("Command #$num WLED brightness must be 0..255 (0 = OFF).")
                    }
                    if (act.effect !in 0 until WLED_EFFECT_NAMES.size) {
                        errors.add("Command #$num WLED effect ID must be 0..${WLED_EFFECT_NAMES.lastIndex}.")
                    }
                    if (act.speed !in 0..255 || act.intensity !in 0..255) {
                        errors.add("Command #$num WLED speed/intensity must be 0..255.")
                    }
                    if (act.r !in 0..255 || act.g !in 0..255 || act.b !in 0..255) {
                        errors.add("Command #$num WLED RGB values must be 0..255.")
                    }
                    if (act.numLeds !in 0..300) {
                        errors.add("Command #$num WLED LED count must be 0 (strip default) or 1..300.")
                    }
                }
                "espnow" -> {
                    if (act.pin !in 0..48) {
                        errors.add("Command #$num ESP-NOW remote pin must be 0..48.")
                    }
                    if (act.op !in 0..5) {
                        errors.add("Command #$num ESP-NOW operation must be 0..5.")
                    }
                    val m = act.mac.trim()
                    if (m.isNotEmpty() && !m.equals("broadcast", ignoreCase = true) && !m.equals("all", ignoreCase = true) &&
                        !m.matches(Regex("^([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}$"))
                    ) {
                        errors.add("Command #$num ESP-NOW MAC must be blank (broadcast) or AA:BB:CC:DD:EE:FF.")
                    }
                }
            }
        }

        return ValidationResult(
            isValid = errors.isEmpty(),
            errors = errors,
            warnings = warnings
        )
    }
}
