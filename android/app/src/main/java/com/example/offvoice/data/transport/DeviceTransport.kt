package com.example.offvoice.data.transport

import com.example.offvoice.data.model.*
import kotlinx.coroutines.flow.Flow

interface DeviceTransport {
    val connectionState: Flow<Boolean>
    val logStream: Flow<String>

    suspend fun getStatus(): Result<StatusResponse>
    suspend fun getEvents(): Result<List<EventItem>>
    suspend fun getMicTest(): Result<MicTestResult>
    suspend fun getConfig(): Result<FullDeviceConfig>
    suspend fun saveConfig(config: FullDeviceConfig): Result<GenericOkResponse>
    suspend fun testAction(action: ActionConfig): Result<GenericOkResponse>
    suspend fun getLedState(): Result<LedState>
    suspend fun setLedState(update: LedUpdateRequest): Result<GenericOkResponse>
    suspend fun getNodes(): Result<NodesResponse>
    suspend fun getSpeaker(): Result<SpeakerStatus>
    suspend fun setSpeaker(mode: Int, autoLearn: Boolean, locked: Boolean): Result<GenericOkResponse>
    suspend fun startSpeakerEnroll(): Result<GenericOkResponse>
    suspend fun resetSpeaker(): Result<GenericOkResponse>
    suspend fun resetConfig(): Result<GenericOkResponse>
    suspend fun rebootDevice(): Result<GenericOkResponse>
}
