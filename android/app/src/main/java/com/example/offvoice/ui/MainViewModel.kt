package com.example.offvoice.ui

import androidx.lifecycle.ViewModel
import androidx.lifecycle.ViewModelProvider
import androidx.lifecycle.viewModelScope
import com.example.offvoice.data.model.*
import com.example.offvoice.data.repository.AppRepository
import com.example.offvoice.data.repository.ValidationResult
import kotlinx.coroutines.flow.*
import kotlinx.coroutines.launch

class MainViewModel(
    private val repository: AppRepository,
) : ViewModel() {

    val connectionMode: StateFlow<ConnectionMode> = repository.connectionModeFlow
    val deviceBaseUrl: StateFlow<String> = repository.deviceBaseUrlFlow
    val savedLanIps: StateFlow<Set<String>> = repository.savedLanIpsFlow
    val crtTheme: StateFlow<CrtTheme> = repository.crtThemeFlow

    val status: StateFlow<StatusResponse?> = repository.statusState
    val isConnected: StateFlow<Boolean> = repository.isConnectedFlow
    val lastLatencyMs: StateFlow<Long?> = repository.lastLatencyMsFlow

    val events: StateFlow<List<EventItem>> = repository.eventsState
    val micTest: StateFlow<MicTestResult?> = repository.micTestState
    val isMicTestRunning: StateFlow<Boolean> = repository.isMicTestRunning

    val ledState: StateFlow<LedState?> = repository.ledState
    val ledLoadVersion: StateFlow<Int> = repository.ledLoadVersion

    val nodesResponse: StateFlow<NodesResponse?> = repository.nodesResponse
    val speakerStatus: StateFlow<SpeakerStatus?> = repository.speakerStatus

    private val _isLedApplying = MutableStateFlow(false)
    val isLedApplying: StateFlow<Boolean> = _isLedApplying.asStateFlow()

    private val _editedConfig = MutableStateFlow<FullDeviceConfig?>(null)
    val editedConfig: StateFlow<FullDeviceConfig?> = _editedConfig.asStateFlow()

    val configLoadVersion: StateFlow<Int> = repository.configLoadVersion

    val hasUnsavedChanges: StateFlow<Boolean> = combine(
        _editedConfig,
        repository.configState
    ) { edited, remote ->
        edited != null && remote != null && edited != remote
    }.stateIn(viewModelScope, SharingStarted.Eagerly, false)

    private val _validationResult = MutableStateFlow(ValidationResult(isValid = true))
    val validationResult: StateFlow<ValidationResult> = _validationResult.asStateFlow()

    private val _isSaving = MutableStateFlow(false)
    val isSaving: StateFlow<Boolean> = _isSaving.asStateFlow()

    private val _showRebootDialog = MutableStateFlow(false)
    val showRebootDialog: StateFlow<Boolean> = _showRebootDialog.asStateFlow()

    private val _userMessage = MutableStateFlow<String?>(null)
    val userMessage: StateFlow<String?> = _userMessage.asStateFlow()

    private val _logs = MutableStateFlow<List<String>>(emptyList())
    val logs: StateFlow<List<String>> = _logs.asStateFlow()

    init {
        // Automatically sync remote config into _editedConfig on initial load or auto-hydrate
        viewModelScope.launch {
            repository.configState.collect { remote ->
                if (remote != null && _editedConfig.value == null) {
                    _editedConfig.value = remote
                    _validationResult.value = repository.validateConfig(remote)
                }
            }
        }

        // Collect serial/network logs
        viewModelScope.launch {
            repository.logStreamFlow.collect { line ->
                _logs.update { list ->
                    val newList = list + line
                    if (newList.size > 200) newList.takeLast(200) else newList
                }
            }
        }

        // Initial fetch
        refreshConfig()
    }

    fun setConnectionMode(mode: ConnectionMode) {
        viewModelScope.launch {
            repository.setConnectionMode(mode)
        }
    }

    fun setDeviceBaseUrl(url: String) {
        viewModelScope.launch {
            repository.setDeviceBaseUrl(url)
            refreshConfig()
        }
    }

    fun setCrtTheme(theme: CrtTheme) {
        viewModelScope.launch {
            repository.setCrtTheme(theme)
        }
    }

    fun refreshConfig() {
        viewModelScope.launch {
            repository.fetchConfig().onSuccess { cfg ->
                _editedConfig.value = cfg
                _validationResult.value = repository.validateConfig(cfg)
            }.onFailure { err ->
                _userMessage.value = "Failed to fetch config: ${err.localizedMessage}"
            }
        }
    }

    fun updateConfig(newConfig: FullDeviceConfig) {
        _editedConfig.value = newConfig
        _validationResult.value = repository.validateConfig(newConfig)
    }

    fun toggleCommand(commandId: Int) {
        val current = _editedConfig.value ?: return
        val updatedCmds = current.commands.map { cmd ->
            if (cmd.id == commandId) cmd.copy(enabled = !cmd.enabled) else cmd
        }
        updateConfig(current.copy(commands = updatedCmds))
    }

    fun addOrUpdateCommand(command: CommandItem) {
        val current = _editedConfig.value
        if (current == null) {
            _userMessage.value = "Device config not loaded yet. Connect first, then add command."
            refreshConfig()
            return
        }
        val existingIdx = current.commands.indexOfFirst { it.id == command.id }
        if (existingIdx < 0 && current.commands.size >= 80) {
            _userMessage.value = "Maximum 80 voice commands allowed."
            return
        }
        val updatedCmds = if (existingIdx >= 0) {
            current.commands.toMutableList().apply { set(existingIdx, command) }
        } else {
            val nextId = (current.commands.maxOfOrNull { it.id } ?: 0) + 1
            current.commands + command.copy(id = nextId)
        }
        updateConfig(current.copy(commands = updatedCmds))
    }

    fun deleteCommand(commandId: Int) {
        val current = _editedConfig.value ?: return
        val updatedCmds = current.commands.filterNot { it.id == commandId }
        updateConfig(current.copy(commands = updatedCmds))
    }

    fun saveConfig() {
        val current = _editedConfig.value ?: return
        val valRes = repository.validateConfig(current)
        _validationResult.value = valRes
        if (!valRes.isValid) {
            _userMessage.value = valRes.errors.firstOrNull() ?: "Configuration has validation errors."
            return
        }

        viewModelScope.launch {
            _isSaving.value = true
            repository.saveConfig(current).onSuccess { res ->
                val msSuffix = lastLatencyMs.value?.let { " (${it}ms)" }.orEmpty()
                if (!res.ok) {
                    _userMessage.value = "Save rejected: ${res.error ?: "unknown error"}"
                } else if (res.rebootRequired) {
                    _showRebootDialog.value = true
                } else {
                    _userMessage.value = "Config saved & applied live$msSuffix!"
                }
            }.onFailure { err ->
                _userMessage.value = "Save failed: ${err.localizedMessage}"
            }
            _isSaving.value = false
        }
    }

    fun testAction(action: ActionConfig) {
        viewModelScope.launch {
            repository.testAction(action).onSuccess { res ->
                val msSuffix = lastLatencyMs.value?.let { " (${it}ms)" }.orEmpty()
                if (!res.ok) {
                    _userMessage.value = "Action error: ${res.error ?: "rejected by device"}"
                } else {
                    _userMessage.value = "Action triggered on device$msSuffix!"
                }
            }.onFailure { err ->
                _userMessage.value = "Action test failed: ${err.localizedMessage}"
            }
        }
    }

    fun runMicTest() {
        viewModelScope.launch {
            repository.runMicTest().onSuccess { res ->
                val msSuffix = lastLatencyMs.value?.let { " (${it}ms)" }.orEmpty()
                _userMessage.value = "Mic Test Completed: ${res.verdict}$msSuffix"
            }.onFailure { err ->
                _userMessage.value = "Mic test failed: ${err.localizedMessage}"
            }
        }
    }

    fun setAppForeground(foreground: Boolean) {
        repository.setAppForeground(foreground)
    }

    fun setActiveTab(route: String) {
        repository.setActiveTab(route)
    }

    override fun onCleared() {
        repository.release()
    }

    fun resetConfig() {
        viewModelScope.launch {
            repository.resetConfig().onSuccess { res ->
                if (!res.ok) {
                    _userMessage.value = "Reset rejected: ${res.error ?: "unknown error"}"
                } else {
                    _userMessage.value = "Config reset to factory defaults."
                    repository.configState.value?.let { cfg ->
                        _editedConfig.value = cfg
                        _validationResult.value = repository.validateConfig(cfg)
                    }
                }
            }.onFailure { err ->
                _userMessage.value = "Reset failed: ${err.localizedMessage}"
            }
        }
    }

    fun rebootDevice() {
        viewModelScope.launch {
            repository.rebootDevice().onSuccess {
                _userMessage.value = "ESP32-S3 rebooting..."
                _showRebootDialog.value = false
            }.onFailure { err ->
                _userMessage.value = "Reboot failed: ${err.localizedMessage}"
            }
        }
    }

    fun dismissRebootDialog() {
        _showRebootDialog.value = false
    }

    fun clearUserMessage() {
        _userMessage.value = null
    }

    fun showMessage(msg: String) {
        _userMessage.value = msg
    }

    fun clearLogs() {
        _logs.value = emptyList()
    }

    fun refreshLedState() {
        viewModelScope.launch {
            repository.fetchLedState().onFailure { err ->
                _userMessage.value = "Failed to fetch LED state: ${err.localizedMessage}"
            }
        }
    }

    fun applyLedState(update: LedUpdateRequest, silent: Boolean = false) {
        viewModelScope.launch {
            _isLedApplying.value = true
            repository.applyLedState(update).onSuccess { res ->
                if (!res.ok) {
                    _userMessage.value = "LED error: ${res.error ?: "rejected"}"
                } else if (!silent) {
                    val msSuffix = lastLatencyMs.value?.let { " (${it}ms)" }.orEmpty()
                    _userMessage.value = "WLED updated$msSuffix"
                }
            }.onFailure { err ->
                _userMessage.value = "LED apply failed: ${err.localizedMessage}"
            }
            _isLedApplying.value = false
        }
    }

    fun saveLedToConfig(update: LedUpdateRequest) {
        val current = _editedConfig.value
        if (current == null) {
            _userMessage.value = "Device config not loaded yet. Connect first."
            refreshConfig()
            return
        }
        val ledCfg = LedConfig(
            pin = update.pin,
            numLeds = update.numLeds,
            brightness = update.brightness,
            effect = update.effect,
            speed = update.speed,
            intensity = update.intensity,
            r = update.r,
            g = update.g,
            b = update.b,
            musicSync = update.musicSync,
            musicGain = update.musicGain
        )
        val updated = current.copy(led = ledCfg)
        updateConfig(updated)
        viewModelScope.launch {
            _isLedApplying.value = true
            repository.applyLedState(update)
            _isLedApplying.value = false
            saveConfig()
        }
    }

    fun refreshNodes() {
        viewModelScope.launch {
            repository.fetchNodes().onFailure { err ->
                _userMessage.value = "Failed to fetch nodes: ${err.localizedMessage}"
            }
        }
    }

    fun refreshSpeaker() {
        viewModelScope.launch {
            repository.fetchSpeaker()
        }
    }

    fun saveSpeaker(mode: Int, autoLearn: Boolean, locked: Boolean) {
        viewModelScope.launch {
            repository.updateSpeaker(mode, autoLearn, locked).onSuccess {
                _userMessage.value = "Voiceprint lock updated!"
            }.onFailure { err ->
                _userMessage.value = "Failed: ${err.localizedMessage}"
            }
        }
    }

    fun enrollSpeaker() {
        viewModelScope.launch {
            repository.enrollSpeaker().onSuccess {
                _userMessage.value = "Speak normally for 2.8 seconds!"
                kotlinx.coroutines.delay(3100)
                repository.fetchSpeaker()
            }.onFailure { err ->
                _userMessage.value = "Enroll failed: ${err.localizedMessage}"
            }
        }
    }

    fun resetSpeaker() {
        viewModelScope.launch {
            repository.resetSpeaker().onSuccess {
                _userMessage.value = "Voiceprint reset (Guest Mode)"
            }
        }
    }

    fun addOrUpdateNode(node: NodeConfig) {
        val current = _editedConfig.value ?: run {
            _userMessage.value = "Connect to hub first."
            return
        }
        val existingIdx = current.nodes.indexOfFirst { it.id == node.id }
        if (existingIdx < 0 && current.nodes.size >= 16) {
            _userMessage.value = "Maximum 16 ESP-NOW nodes allowed."
            return
        }
        val updated = if (existingIdx >= 0) {
            current.nodes.toMutableList().apply { set(existingIdx, node) }
        } else {
            val nextId = (current.nodes.maxOfOrNull { it.id } ?: 0) + 1
            current.nodes + node.copy(id = nextId)
        }
        updateConfig(current.copy(nodes = updated))
    }

    fun deleteNode(nodeId: Int) {
        val current = _editedConfig.value ?: return
        updateConfig(current.copy(nodes = current.nodes.filterNot { it.id == nodeId }))
    }

    fun clearEvents() {
        repository.clearEvents()
    }

    class Factory(private val repository: AppRepository) : ViewModelProvider.Factory {
        @Suppress("UNCHECKED_CAST")
        override fun <T : ViewModel> create(modelClass: Class<T>): T {
            return MainViewModel(repository) as T
        }
    }
}
