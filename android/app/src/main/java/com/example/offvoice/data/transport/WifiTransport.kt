package com.example.offvoice.data.transport

import android.content.Context
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.os.SystemClock
import android.util.Log
import com.example.offvoice.data.model.*
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asSharedFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlinx.coroutines.withContext
import kotlinx.serialization.encodeToString
import kotlinx.serialization.json.Json
import okhttp3.Call
import okhttp3.Callback
import okhttp3.ConnectionPool
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import okhttp3.Response
import java.io.IOException
import java.net.InetAddress
import java.net.Proxy
import java.net.Socket
import java.net.URI
import java.util.concurrent.TimeUnit
import javax.net.SocketFactory
import kotlin.coroutines.resume
import kotlin.coroutines.resumeWithException

class WifiTransport(
    context: Context,
    private val baseUrlProvider: () -> String,
) : DeviceTransport {

    companion object {
        private const val TAG = "OffVoiceNet"
        private val JSON_MEDIA_TYPE = "application/json; charset=utf-8".toMediaType()
        private val EMPTY_JSON_BODY = "".toRequestBody(JSON_MEDIA_TYPE)
    }

    private val json = Json {
        ignoreUnknownKeys = true
        isLenient = true
        coerceInputValues = true
        encodeDefaults = true
    }

    private val connectivityManager =
        context.applicationContext.getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager

    @Volatile
    private var wifiNetwork: Network? = findActiveWifiNetwork()

    @Volatile
    private var consecutivePollFailures: Int = 0

    private val connectionPool = ConnectionPool(2, 20, TimeUnit.SECONDS)

    private val wifiCallback = object : ConnectivityManager.NetworkCallback() {
        override fun onAvailable(network: Network) {
            val caps = connectivityManager?.getNetworkCapabilities(network)
            if (caps?.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) == true) {
                if (wifiNetwork != network) {
                    wifiNetwork = network
                    consecutivePollFailures = 0
                    connectionPool.evictAll()
                }
            }
        }

        override fun onLost(network: Network) {
            if (wifiNetwork == network) {
                wifiNetwork = findActiveWifiNetwork()
                connectionPool.evictAll()
            }
        }
    }

    init {
        registerWifiCallback()
    }

    private fun registerWifiCallback() {
        val cm = connectivityManager ?: return
        try {
            val request = NetworkRequest.Builder()
                .addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
                .build()
            cm.registerNetworkCallback(request, wifiCallback)
        } catch (e: Exception) {
            Log.w(TAG, "Failed to register Wi-Fi callback: ${e.message}")
        }
    }

    fun release() {
        try {
            connectivityManager?.unregisterNetworkCallback(wifiCallback)
        } catch (_: Exception) {
        }
        connectionPool.evictAll()
    }

    @Suppress("DEPRECATION")
    private fun findActiveWifiNetwork(): Network? {
        val cm = connectivityManager ?: return null
        return runCatching {
            cm.allNetworks.firstOrNull { net ->
                cm.getNetworkCapabilities(net)?.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) == true
            }
        }.getOrNull()
    }

    private fun extractHost(url: String): String {
        return runCatching { URI(url).host.orEmpty() }.getOrDefault("")
    }

    private fun isLocalHost(host: String): Boolean {
        val h = host.lowercase()
        if (h == "localhost" || h.endsWith(".local")) return true
        val parts = h.split('.')
        if (parts.size != 4) return false
        val a = parts[0].toIntOrNull() ?: return false
        val b = parts[1].toIntOrNull() ?: return false
        val c = parts[2].toIntOrNull() ?: return false
        val d = parts[3].toIntOrNull() ?: return false
        if (a !in 0..255 || b !in 0..255 || c !in 0..255 || d !in 0..255) return false
        return a == 10 || (a == 192 && b == 168) || (a == 172 && b in 16..31) || a == 127
    }

    // Disables Nagle's algorithm and binds local/SoftAP requests directly to the Wi-Fi Network
    // so Android does not route 192.168.4.1 over mobile data when the ESP32 AP has no internet.
    private inner class WifiLocalSocketFactory(
        private val delegate: SocketFactory = getDefault(),
    ) : SocketFactory() {
        private fun configure(socket: Socket, host: String): Socket {
            try {
                socket.tcpNoDelay = true
            } catch (_: Exception) {
            }
            if (isLocalHost(host)) {
                val net = wifiNetwork ?: findActiveWifiNetwork().also { wifiNetwork = it }
                if (net != null) {
                    try {
                        net.bindSocket(socket)
                    } catch (e: Exception) {
                        Log.w(TAG, "bindSocket failed for $host: ${e.message}")
                        // Drop stale network handle so ENONET does not repeat on every request
                        if (wifiNetwork == net) {
                            wifiNetwork = null
                        }
                    }
                }
            }
            return socket
        }

        private fun socketFactoryFor(host: String): SocketFactory {
            if (isLocalHost(host)) {
                val net = wifiNetwork ?: findActiveWifiNetwork().also { wifiNetwork = it }
                if (net != null) {
                    return net.socketFactory
                }
            }
            return delegate
        }

        override fun createSocket(): Socket =
            configure(delegate.createSocket(), extractHost(getBaseUrl()))

        override fun createSocket(host: String, port: Int): Socket {
            val s = socketFactoryFor(host).createSocket(host, port)
            try { s.tcpNoDelay = true } catch (_: Exception) {}
            return s
        }

        override fun createSocket(
            host: String,
            port: Int,
            localHost: InetAddress,
            localPort: Int,
        ): Socket {
            val s = socketFactoryFor(host).createSocket(host, port, localHost, localPort)
            try { s.tcpNoDelay = true } catch (_: Exception) {}
            return s
        }

        override fun createSocket(host: InetAddress, port: Int): Socket {
            val h = host.hostAddress.orEmpty()
            val s = socketFactoryFor(h).createSocket(host, port)
            try { s.tcpNoDelay = true } catch (_: Exception) {}
            return s
        }

        override fun createSocket(
            address: InetAddress,
            port: Int,
            localAddress: InetAddress,
            localPort: Int,
        ): Socket {
            val h = address.hostAddress.orEmpty()
            val s = socketFactoryFor(h).createSocket(address, port, localAddress, localPort)
            try { s.tcpNoDelay = true } catch (_: Exception) {}
            return s
        }
    }

    private val commandClient = OkHttpClient.Builder()
        .connectionPool(connectionPool)
        .proxy(Proxy.NO_PROXY)
        .socketFactory(WifiLocalSocketFactory())
        .connectTimeout(2500, TimeUnit.MILLISECONDS)
        .readTimeout(4500, TimeUnit.MILLISECONDS)
        .writeTimeout(2500, TimeUnit.MILLISECONDS)
        .callTimeout(7000, TimeUnit.MILLISECONDS)
        .retryOnConnectionFailure(true)
        .build()

    // Background polling client (shares connection pool & dispatcher)
    private val pollClient = commandClient.newBuilder()
        .connectTimeout(2000, TimeUnit.MILLISECONDS)
        .readTimeout(2500, TimeUnit.MILLISECONDS)
        .writeTimeout(1500, TimeUnit.MILLISECONDS)
        .callTimeout(4000, TimeUnit.MILLISECONDS)
        .retryOnConnectionFailure(false)
        .build()

    // Longer read budget for audio capture during mic diagnostics
    private val micTestClient = commandClient.newBuilder()
        .readTimeout(8000, TimeUnit.MILLISECONDS)
        .callTimeout(10000, TimeUnit.MILLISECONDS)
        .build()

    private val _connectionState = MutableStateFlow(false)
    override val connectionState: Flow<Boolean> = _connectionState.asStateFlow()

    private val _lastLatencyMs = MutableStateFlow<Long?>(null)
    val lastLatencyMs: Flow<Long?> = _lastLatencyMs.asStateFlow()

    private val _logStream = MutableSharedFlow<String>(extraBufferCapacity = 100)
    override val logStream: Flow<String> = _logStream.asSharedFlow()

    private fun getBaseUrl(): String {
        var url = baseUrlProvider().trim()
        if (!url.startsWith("http://") && !url.startsWith("https://")) {
            url = "http://$url"
        }
        return url.removeSuffix("/")
    }

    @Volatile
    var apiToken: String = ""

    private fun buildRequest(url: String): Request.Builder {
        val builder = Request.Builder()
            .url(url)
            .header("Connection", "keep-alive")
            .header("Accept", "application/json")
        if (apiToken.isNotBlank()) {
            builder.header("X-OffVoice-Token", apiToken)
        }
        return builder
    }

    private suspend fun executeCancellable(
        httpClient: OkHttpClient,
        request: Request,
    ): String = suspendCancellableCoroutine { cont ->
        val call = httpClient.newCall(request)
        cont.invokeOnCancellation {
            call.cancel()
        }
        call.enqueue(object : Callback {
            override fun onFailure(call: Call, e: IOException) {
                if (cont.isActive) {
                    cont.resumeWithException(e)
                }
            }

            override fun onResponse(call: Call, response: Response) {
                try {
                    response.use { res ->
                        if (!res.isSuccessful) {
                            throw IOException("HTTP ${res.code}")
                        }
                        val body = res.body?.string() ?: throw IOException("Empty body")
                        if (cont.isActive) {
                            cont.resume(body)
                        }
                    }
                } catch (e: Exception) {
                    if (cont.isActive) {
                        cont.resumeWithException(e)
                    }
                }
            }
        })
    }

    private suspend inline fun <T> runNetworkCall(
        label: String,
        markOfflineOnFailure: Boolean = false,
        crossinline block: suspend () -> T,
    ): Result<T> = withContext(Dispatchers.IO) {
        val startMs = SystemClock.elapsedRealtime()
        try {
            val result = block()
            val elapsed = SystemClock.elapsedRealtime() - startMs
            consecutivePollFailures = 0
            _connectionState.value = true
            _lastLatencyMs.value = elapsed
            Log.d(TAG, "$label OK in ${elapsed}ms (wifiBound=${wifiNetwork != null})")
            Result.success(result)
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            val elapsed = SystemClock.elapsedRealtime() - startMs
            Log.w(TAG, "$label FAIL in ${elapsed}ms (wifiBound=${wifiNetwork != null}): ${e.message}")
            if (markOfflineOnFailure) {
                consecutivePollFailures++
                // Hysteresis: avoid flashing OFFLINE on a single transient packet drop
                if (consecutivePollFailures >= 2) {
                    _connectionState.value = false
                    _lastLatencyMs.value = null
                }
            }
            Result.failure(e)
        }
    }

    override suspend fun getStatus(): Result<StatusResponse> =
        runNetworkCall("GET /api/status", markOfflineOnFailure = true) {
            val request = buildRequest("${getBaseUrl()}/api/status").get().build()
            val body = executeCancellable(pollClient, request)
            json.decodeFromString<StatusResponse>(body)
        }

    override suspend fun getEvents(): Result<List<EventItem>> =
        runNetworkCall("GET /api/events", markOfflineOnFailure = true) {
            val request = buildRequest("${getBaseUrl()}/api/events").get().build()
            val body = executeCancellable(pollClient, request)
            json.decodeFromString<List<EventItem>>(body)
        }

    override suspend fun getMicTest(): Result<MicTestResult> = runNetworkCall("GET /api/mic_test") {
        val request = buildRequest("${getBaseUrl()}/api/mic_test").get().build()
        val body = executeCancellable(micTestClient, request)
        json.decodeFromString<MicTestResult>(body)
    }

    override suspend fun getConfig(): Result<FullDeviceConfig> = runNetworkCall("GET /api/config") {
        val request = buildRequest("${getBaseUrl()}/api/config").get().build()
        val body = executeCancellable(commandClient, request)
        json.decodeFromString<FullDeviceConfig>(body)
    }

    override suspend fun saveConfig(config: FullDeviceConfig): Result<GenericOkResponse> =
        runNetworkCall("POST /api/config") {
            val jsonString = json.encodeToString(config)
            val request = buildRequest("${getBaseUrl()}/api/config")
                .post(jsonString.toRequestBody(JSON_MEDIA_TYPE))
                .build()
            val body = executeCancellable(commandClient, request)
            json.decodeFromString<GenericOkResponse>(body)
        }

    override suspend fun testAction(action: ActionConfig): Result<GenericOkResponse> =
        runNetworkCall("POST /api/test") {
            val jsonString = json.encodeToString(action)
            val request = buildRequest("${getBaseUrl()}/api/test")
                .post(jsonString.toRequestBody(JSON_MEDIA_TYPE))
                .build()
            val body = executeCancellable(commandClient, request)
            json.decodeFromString<GenericOkResponse>(body)
        }

    override suspend fun getLedState(): Result<LedState> =
        runNetworkCall("GET /api/led", markOfflineOnFailure = true) {
            val request = buildRequest("${getBaseUrl()}/api/led").get().build()
            val body = executeCancellable(pollClient, request)
            json.decodeFromString<LedState>(body)
        }

    override suspend fun setLedState(update: LedUpdateRequest): Result<GenericOkResponse> =
        runNetworkCall("POST /api/led") {
            val jsonString = json.encodeToString(update)
            val request = buildRequest("${getBaseUrl()}/api/led")
                .post(jsonString.toRequestBody(JSON_MEDIA_TYPE))
                .build()
            val body = executeCancellable(commandClient, request)
            json.decodeFromString<GenericOkResponse>(body)
        }

    override suspend fun getNodes(): Result<NodesResponse> =
        runNetworkCall("GET /api/nodes") {
            val request = buildRequest("${getBaseUrl()}/api/nodes").get().build()
            val body = executeCancellable(pollClient, request)
            json.decodeFromString<NodesResponse>(body)
        }

    override suspend fun getSpeaker(): Result<SpeakerStatus> =
        runNetworkCall("GET /api/speaker") {
            val request = buildRequest("${getBaseUrl()}/api/speaker").get().build()
            val body = executeCancellable(pollClient, request)
            json.decodeFromString<SpeakerStatus>(body)
        }

    override suspend fun setSpeaker(mode: Int, autoLearn: Boolean, locked: Boolean): Result<GenericOkResponse> =
        runNetworkCall("POST /api/speaker") {
            val payload = """{"mode":$mode,"auto_learn":$autoLearn,"locked":$locked}"""
            val request = buildRequest("${getBaseUrl()}/api/speaker")
                .post(payload.toRequestBody(JSON_MEDIA_TYPE))
                .build()
            val body = executeCancellable(commandClient, request)
            json.decodeFromString<GenericOkResponse>(body)
        }

    override suspend fun startSpeakerEnroll(): Result<GenericOkResponse> =
        runNetworkCall("POST /api/speaker/enroll") {
            val request = buildRequest("${getBaseUrl()}/api/speaker/enroll")
                .post(EMPTY_JSON_BODY)
                .build()
            val body = executeCancellable(commandClient, request)
            json.decodeFromString<GenericOkResponse>(body)
        }

    override suspend fun resetSpeaker(): Result<GenericOkResponse> =
        runNetworkCall("POST /api/speaker/reset") {
            val request = buildRequest("${getBaseUrl()}/api/speaker/reset")
                .post(EMPTY_JSON_BODY)
                .build()
            val body = executeCancellable(commandClient, request)
            json.decodeFromString<GenericOkResponse>(body)
        }

    override suspend fun resetConfig(): Result<GenericOkResponse> =
        runNetworkCall("POST /api/reset") {
            val request = buildRequest("${getBaseUrl()}/api/reset")
                .post(EMPTY_JSON_BODY)
                .build()
            val body = executeCancellable(commandClient, request)
            json.decodeFromString<GenericOkResponse>(body)
        }

    override suspend fun rebootDevice(): Result<GenericOkResponse> =
        runNetworkCall("POST /api/reboot") {
            val request = buildRequest("${getBaseUrl()}/api/reboot")
                .post(EMPTY_JSON_BODY)
                .build()
            val body = executeCancellable(commandClient, request)
            json.decodeFromString<GenericOkResponse>(body)
        }
}
