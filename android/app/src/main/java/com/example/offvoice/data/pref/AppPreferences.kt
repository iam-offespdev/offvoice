package com.example.offvoice.data.pref

import android.content.Context
import androidx.datastore.core.DataStore
import androidx.datastore.preferences.core.Preferences
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.stringPreferencesKey
import androidx.datastore.preferences.core.stringSetPreferencesKey
import androidx.datastore.preferences.preferencesDataStore
import com.example.offvoice.data.model.ConnectionMode
import com.example.offvoice.data.model.CrtTheme
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.map

private val Context.dataStore: DataStore<Preferences> by preferencesDataStore(name = "offvoice_prefs")

class AppPreferences(private val context: Context) {

    companion object {
        private val KEY_CONNECTION_MODE = stringPreferencesKey("connection_mode")
        private val KEY_DEVICE_BASE_URL = stringPreferencesKey("device_base_url")
        private val KEY_SAVED_LAN_IPS = stringSetPreferencesKey("saved_lan_ips")
        private val KEY_CRT_THEME = stringPreferencesKey("crt_theme")
    }

    val connectionModeFlow: Flow<ConnectionMode> = context.dataStore.data.map { prefs ->
        val modeStr = prefs[KEY_CONNECTION_MODE] ?: ConnectionMode.WIFI.name
        runCatching { ConnectionMode.valueOf(modeStr) }.getOrDefault(ConnectionMode.WIFI)
    }

    val deviceBaseUrlFlow: Flow<String> = context.dataStore.data.map { prefs ->
        prefs[KEY_DEVICE_BASE_URL] ?: "http://192.168.4.1"
    }

    val savedLanIpsFlow: Flow<Set<String>> = context.dataStore.data.map { prefs ->
        prefs[KEY_SAVED_LAN_IPS] ?: setOf("http://192.168.4.1")
    }

    val crtThemeFlow: Flow<CrtTheme> = context.dataStore.data.map { prefs ->
        val themeStr = prefs[KEY_CRT_THEME] ?: CrtTheme.GREEN.name
        runCatching { CrtTheme.valueOf(themeStr) }.getOrDefault(CrtTheme.GREEN)
    }

    suspend fun setConnectionMode(mode: ConnectionMode) {
        context.dataStore.edit { prefs ->
            prefs[KEY_CONNECTION_MODE] = mode.name
        }
    }

    suspend fun setDeviceBaseUrl(url: String) {
        val formattedUrl = sanitizeUrl(url)
        context.dataStore.edit { prefs ->
            prefs[KEY_DEVICE_BASE_URL] = formattedUrl
            val currentIps = prefs[KEY_SAVED_LAN_IPS] ?: setOf("http://192.168.4.1")
            prefs[KEY_SAVED_LAN_IPS] = currentIps + formattedUrl
        }
    }

    suspend fun setCrtTheme(theme: CrtTheme) {
        context.dataStore.edit { prefs ->
            prefs[KEY_CRT_THEME] = theme.name
        }
    }

    private fun sanitizeUrl(input: String): String {
        var trimmed = input.trim()
        if (!trimmed.startsWith("http://") && !trimmed.startsWith("https://")) {
            trimmed = "http://$trimmed"
        }
        return trimmed.removeSuffix("/")
    }
}
