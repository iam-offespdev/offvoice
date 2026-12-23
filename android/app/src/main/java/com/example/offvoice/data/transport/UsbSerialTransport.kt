package com.example.offvoice.data.transport

import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.hardware.usb.UsbManager
import android.os.Build
import com.example.offvoice.data.model.*
import com.hoho.android.usbserial.driver.CdcAcmSerialDriver
import com.hoho.android.usbserial.driver.ProbeTable
import com.hoho.android.usbserial.driver.UsbSerialPort
import com.hoho.android.usbserial.driver.UsbSerialProber
import com.hoho.android.usbserial.util.SerialInputOutputManager
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asSharedFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import kotlinx.serialization.encodeToString
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.decodeFromJsonElement
import kotlinx.serialization.json.jsonPrimitive
import java.io.IOException
import java.util.concurrent.ConcurrentHashMap

class UsbSerialTransport(
    private val context: Context
) : DeviceTransport, SerialInputOutputManager.Listener {

    companion object {
        private const val POLL_TIMEOUT_MS = 1500L
        private const val COMMAND_TIMEOUT_MS = 4500L
        private const val MIC_TEST_TIMEOUT_MS = 8000L
    }

    private val json = Json {
        ignoreUnknownKeys = true
        isLenient = true
        coerceInputValues = true
        encodeDefaults = true
    }

    private var usbPort: UsbSerialPort? = null
    private var ioManager: SerialInputOutputManager? = null

    private val _connectionState = MutableStateFlow(false)
    override val connectionState: Flow<Boolean> = _connectionState.asStateFlow()

    private val _lastLatencyMs = MutableStateFlow<Long?>(null)
    val lastLatencyMs: Flow<Long?> = _lastLatencyMs.asStateFlow()

    private val _logStream = MutableSharedFlow<String>(extraBufferCapacity = 200)
    override val logStream: Flow<String> = _logStream.asSharedFlow()

    private val pendingResponses = ConcurrentHashMap<String, CompletableDeferred<JsonObject>>()
    private val sendMutex = Mutex()

    private val eventList = mutableListOf<EventItem>()
    private val lineBuffer = StringBuilder()

    fun connectUsb(): Boolean {
        val manager = context.getSystemService(Context.USB_SERVICE) as? UsbManager ?: return false

        val customTable = ProbeTable()
        customTable.addProduct(0x303A, 0x1001, CdcAcmSerialDriver::class.java)
        val prober = UsbSerialProber(customTable)

        var drivers = UsbSerialProber.getDefaultProber().findAllDrivers(manager)
        if (drivers.isEmpty()) {
            drivers = prober.findAllDrivers(manager)
        }

        if (drivers.isEmpty()) {
            _connectionState.value = false
            return false
        }

        val driver = drivers.first()
        if (!manager.hasPermission(driver.device)) {
            val flags = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                PendingIntent.FLAG_MUTABLE
            } else {
                0
            }
            val permIntent = PendingIntent.getBroadcast(
                context,
                0,
                Intent("com.example.offvoice.USB_PERMISSION").setPackage(context.packageName),
                flags
            )
            runCatching { manager.requestPermission(driver.device, permIntent) }
            _logStream.tryEmit("[USB] Permission requested — approve USB dialog and retry.")
            _connectionState.value = false
            return false
        }
        val connection = manager.openDevice(driver.device)
        if (connection == null) {
            _connectionState.value = false
            return false
        }

        return try {
            val port = driver.ports[0]
            port.open(connection)
            port.setParameters(115200, 8, UsbSerialPort.STOPBITS_1, UsbSerialPort.PARITY_NONE)
            port.dtr = true
            port.rts = true

            val io = SerialInputOutputManager(port, this)
            io.start()

            usbPort = port
            ioManager = io
            _connectionState.value = true
            true
        } catch (e: Exception) {
            _connectionState.value = false
            false
        }
    }

    fun disconnect() {
        try {
            ioManager?.stop()
            ioManager = null
            usbPort?.close()
            usbPort = null
        } catch (_: Exception) {}
        synchronized(lineBuffer) { lineBuffer.clear() }
        synchronized(eventList) { eventList.clear() }
        _lastLatencyMs.value = null
        _connectionState.value = false
    }

    fun clearEvents() {
        synchronized(eventList) { eventList.clear() }
    }

    override fun onNewData(data: ByteArray?) {
        if (data == null || data.isEmpty()) return
        val str = String(data, Charsets.UTF_8)
        synchronized(lineBuffer) {
            lineBuffer.append(str)
            while (true) {
                val newlineIdx = lineBuffer.indexOf('\n')
                if (newlineIdx < 0) break
                val line = lineBuffer.substring(0, newlineIdx).trimEnd('\r')
                lineBuffer.delete(0, newlineIdx + 1)
                processLine(line)
            }
        }
    }

    override fun onRunError(e: Exception?) {
        _connectionState.value = false
    }

    private fun processLine(line: String) {
        if (line.isEmpty()) return
        if (line.startsWith("@@VS@@")) {
            val jsonStr = line.removePrefix("@@VS@@").trim()
            try {
                val element = json.parseToJsonElement(jsonStr)
                if (element is JsonObject) {
                    val type = element["type"]?.jsonPrimitive?.content ?: ""

                    if (type == "event") {
                        val event = json.decodeFromJsonElement<EventItem>(element)
                        synchronized(eventList) {
                            eventList.add(0, event)
                            if (eventList.size > 64) eventList.removeAt(eventList.size - 1)
                        }
                    }

                    val deferred = pendingResponses.remove(type)
                    deferred?.complete(element)
                }
            } catch (e: Exception) {
                _logStream.tryEmit("[JSON ERR] $jsonStr")
            }
        } else {
            _logStream.tryEmit(line)
        }
    }

    private suspend fun executeCommand(
        typeKey: String,
        payloadJson: String,
        timeoutMs: Long = COMMAND_TIMEOUT_MS
    ): Result<JsonObject> = sendMutex.withLock {
        withContext(Dispatchers.IO) {
            if (usbPort == null && !connectUsb()) {
                return@withContext Result.failure(IOException("USB Serial not connected"))
            }

            val deferred = CompletableDeferred<JsonObject>()
            pendingResponses[typeKey] = deferred

            try {
                val startMs = android.os.SystemClock.elapsedRealtime()
                val bytes = (payloadJson + "\n").toByteArray(Charsets.UTF_8)
                usbPort?.write(bytes, 1500)

                val response = withTimeoutOrNull(timeoutMs) {
                    deferred.await()
                }

                if (response != null) {
                    _lastLatencyMs.value = android.os.SystemClock.elapsedRealtime() - startMs
                    Result.success(response)
                } else {
                    if (typeKey == "status") _lastLatencyMs.value = null
                    Result.failure(IOException("USB response timeout for $typeKey"))
                }
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                _connectionState.value = false
                _lastLatencyMs.value = null
                Result.failure(e)
            } finally {
                pendingResponses.remove(typeKey)
            }
        }
    }

    override suspend fun getStatus(): Result<StatusResponse> {
        val payload = """{"cmd":"get_status"}"""
        val res = executeCommand("status", payload, timeoutMs = POLL_TIMEOUT_MS)
        return res.mapCatching { jsonObject ->
            val data = jsonObject["data"] ?: throw Exception("Missing data field")
            json.decodeFromJsonElement<StatusResponse>(data)
        }
    }

    override suspend fun getEvents(): Result<List<EventItem>> {
        return synchronized(eventList) {
            Result.success(eventList.toList())
        }
    }

    override suspend fun getMicTest(): Result<MicTestResult> {
        val payload = """{"cmd":"mic_test"}"""
        val res = executeCommand("mic_test", payload, timeoutMs = MIC_TEST_TIMEOUT_MS)
        return res.mapCatching { jsonObject ->
            val data = jsonObject["data"] ?: throw Exception("Missing data field")
            json.decodeFromJsonElement<MicTestResult>(data)
        }
    }

    override suspend fun getConfig(): Result<FullDeviceConfig> {
        val payload = """{"cmd":"get_config"}"""
        val res = executeCommand("config", payload)
        return res.mapCatching { jsonObject ->
            val data = jsonObject["data"] ?: throw Exception("Missing data field")
            json.decodeFromJsonElement<FullDeviceConfig>(data)
        }
    }

    override suspend fun saveConfig(config: FullDeviceConfig): Result<GenericOkResponse> {
        val dataStr = json.encodeToString(config)
        val payload = """{"cmd":"set_config","data":$dataStr}"""
        val res = executeCommand("config_saved", payload)
        return res.mapCatching { jsonObject ->
            json.decodeFromJsonElement<GenericOkResponse>(jsonObject)
        }
    }

    override suspend fun testAction(action: ActionConfig): Result<GenericOkResponse> {
        val actionStr = json.encodeToString(action)
        val payload = """{"cmd":"test_action","action":$actionStr}"""
        val res = executeCommand("test_result", payload)
        return res.mapCatching { jsonObject ->
            json.decodeFromJsonElement<GenericOkResponse>(jsonObject)
        }
    }

    override suspend fun getLedState(): Result<LedState> {
        val payload = """{"cmd":"get_led"}"""
        val res = executeCommand("led", payload, timeoutMs = POLL_TIMEOUT_MS)
        return res.mapCatching { jsonObject ->
            val data = jsonObject["data"] ?: throw Exception("Missing data field")
            json.decodeFromJsonElement<LedState>(data)
        }
    }

    override suspend fun setLedState(update: LedUpdateRequest): Result<GenericOkResponse> {
        val dataStr = json.encodeToString(update)
        val payload = """{"cmd":"set_led","data":$dataStr}"""
        val res = executeCommand("led_saved", payload)
        return res.mapCatching { jsonObject ->
            json.decodeFromJsonElement<GenericOkResponse>(jsonObject)
        }
    }

    override suspend fun getNodes(): Result<NodesResponse> {
        val payload = """{"cmd":"get_nodes"}"""
        val res = executeCommand("nodes", payload, timeoutMs = POLL_TIMEOUT_MS)
        return res.mapCatching { jsonObject ->
            val data = jsonObject["data"] ?: throw Exception("Missing data field")
            json.decodeFromJsonElement<NodesResponse>(data)
        }
    }

    override suspend fun getSpeaker(): Result<SpeakerStatus> {
        val payload = """{"cmd":"get_speaker"}"""
        val res = executeCommand("speaker", payload, timeoutMs = POLL_TIMEOUT_MS)
        return res.mapCatching { jsonObject ->
            val data = jsonObject["data"] ?: throw Exception("Missing data field")
            json.decodeFromJsonElement<SpeakerStatus>(data)
        }
    }

    override suspend fun setSpeaker(mode: Int, autoLearn: Boolean, locked: Boolean): Result<GenericOkResponse> {
        val payload = """{"cmd":"set_speaker","data":{"mode":$mode,"auto_learn":$autoLearn,"locked":$locked}}"""
        val res = executeCommand("speaker_saved", payload)
        return res.mapCatching { jsonObject -> json.decodeFromJsonElement<GenericOkResponse>(jsonObject) }
    }

    override suspend fun startSpeakerEnroll(): Result<GenericOkResponse> {
        val res = executeCommand("speaker_enroll", """{"cmd":"spk_enroll"}""")
        return res.mapCatching { jsonObject -> json.decodeFromJsonElement<GenericOkResponse>(jsonObject) }
    }

    override suspend fun resetSpeaker(): Result<GenericOkResponse> {
        val res = executeCommand("speaker_reset", """{"cmd":"spk_reset"}""")
        return res.mapCatching { jsonObject -> json.decodeFromJsonElement<GenericOkResponse>(jsonObject) }
    }

    override suspend fun resetConfig(): Result<GenericOkResponse> {
        val payload = """{"cmd":"reset_config"}"""
        val res = executeCommand("reset_ok", payload)
        return res.mapCatching { jsonObject ->
            json.decodeFromJsonElement<GenericOkResponse>(jsonObject)
        }
    }

    override suspend fun rebootDevice(): Result<GenericOkResponse> {
        val payload = """{"cmd":"reboot"}"""
        val res = executeCommand("rebooting", payload)
        return res.mapCatching {
            GenericOkResponse(ok = true, rebooting = true)
        }
    }
}
