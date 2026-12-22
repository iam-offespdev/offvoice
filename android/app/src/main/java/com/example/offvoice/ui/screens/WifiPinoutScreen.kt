package com.example.offvoice.ui.screens

import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.CloudUpload
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Save
import androidx.compose.material.icons.filled.Visibility
import androidx.compose.material.icons.filled.VisibilityOff
import androidx.compose.material.icons.filled.Warning
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.example.offvoice.data.model.WifiConfig
import com.example.offvoice.ui.MainViewModel
import com.example.offvoice.ui.components.PhosphorButton
import com.example.offvoice.ui.components.PhosphorChip
import com.example.offvoice.ui.theme.LocalCrtColors

@Composable
fun WifiPinoutScreen(
    viewModel: MainViewModel,
    modifier: Modifier = Modifier
) {
    val crt = LocalCrtColors.current
    val configState by viewModel.editedConfig.collectAsState()
    val configLoadVersion by viewModel.configLoadVersion.collectAsState()
    val isSaving by viewModel.isSaving.collectAsState()
    val otaInfo by viewModel.otaInfo.collectAsState()
    val otaProgress by viewModel.otaProgress.collectAsState()
    val isOtaUploading by viewModel.isOtaUploading.collectAsState()
    var showStaPass by remember { mutableStateOf(false) }

    val otaPicker = rememberLauncherForActivityResult(
        contract = ActivityResultContracts.OpenDocument()
    ) { uri ->
        if (uri != null) {
            viewModel.uploadOtaFirmware(uri)
        }
    }

    val currentConfig = configState

    var apSsid by remember(configLoadVersion) { mutableStateOf(currentConfig?.wifi?.apSsid.orEmpty()) }
    var apPass by remember(configLoadVersion) { mutableStateOf(currentConfig?.wifi?.apPass.orEmpty()) }
    var staSsid by remember(configLoadVersion) { mutableStateOf(currentConfig?.wifi?.staSsid.orEmpty()) }
    var staPass by remember(configLoadVersion) { mutableStateOf(currentConfig?.wifi?.staPass.orEmpty()) }

    val updateWifi = {
        val latest = viewModel.editedConfig.value ?: currentConfig
        if (latest != null) {
            val newWifi = WifiConfig(
                apSsid = apSsid,
                apPass = apPass,
                staSsid = staSsid,
                staPass = staPass
            )
            viewModel.updateConfig(latest.copy(wifi = newWifi))
        }
    }

    val isApPassInvalid = apPass.isNotEmpty() && apPass.length < 8

    Column(
        modifier = modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(16.dp)
    ) {
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween,
            modifier = Modifier.fillMaxWidth()
        ) {
            Text(
                text = "WI-FI & PINOUT REFERENCE",
                fontSize = 15.sp,
                fontFamily = FontFamily.Monospace,
                fontWeight = FontWeight.Bold,
                color = crt.accent
            )

            PhosphorButton(
                text = if (isSaving) "Saving..." else "Save Wi-Fi",
                icon = Icons.Default.Save,
                onClick = { viewModel.saveConfig() },
                isPrimary = true,
                enabled = currentConfig != null && !isSaving && !isApPassInvalid
            )
        }

        if (currentConfig == null) {
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(crt.surface, RoundedCornerShape(14.dp))
                    .border(1.dp, crt.border, RoundedCornerShape(14.dp))
                    .padding(16.dp)
            ) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.SpaceBetween,
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text(
                            text = "WI-FI CONFIG NOT LOADED",
                            fontSize = 12.sp,
                            fontFamily = FontFamily.Monospace,
                            fontWeight = FontWeight.Bold,
                            color = crt.warning
                        )
                        Text(
                            text = "Connect to the ESP32-S3 to edit Wi-Fi settings.",
                            fontSize = 12.sp,
                            color = crt.textSoft
                        )
                    }
                    Spacer(modifier = Modifier.width(8.dp))
                    PhosphorButton(
                        text = "Retry",
                        icon = Icons.Default.Refresh,
                        onClick = { viewModel.refreshConfig() },
                        isPrimary = true
                    )
                }
            }
        } else {

        // SoftAP Wi-Fi Settings Card
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .background(crt.surface, RoundedCornerShape(14.dp))
                .border(1.dp, crt.border, RoundedCornerShape(14.dp))
                .padding(14.dp)
        ) {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Text(
                    text = "ESP32-S3 SOFTAP HOTSPOT (DEFAULT 192.168.4.1)",
                    fontSize = 12.sp,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold,
                    color = crt.text
                )

                OutlinedTextField(
                    value = apSsid,
                    onValueChange = {
                        apSsid = it
                        updateWifi()
                    },
                    label = { Text("SoftAP SSID") },
                    modifier = Modifier.fillMaxWidth()
                )

                OutlinedTextField(
                    value = apPass,
                    onValueChange = {
                        apPass = it
                        updateWifi()
                    },
                    label = { Text("SoftAP Password (empty or 8+ chars)") },
                    isError = isApPassInvalid,
                    supportingText = {
                        if (isApPassInvalid) {
                            Text("Password must be at least 8 characters.", color = crt.danger)
                        }
                    },
                    modifier = Modifier.fillMaxWidth()
                )
            }
        }

        // Home Wi-Fi (STA) Card
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .background(crt.surface, RoundedCornerShape(14.dp))
                .border(1.dp, crt.border, RoundedCornerShape(14.dp))
                .padding(14.dp)
        ) {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Text(
                    text = "HOME WI-FI NETWORK (STA MODE PRESET)",
                    fontSize = 12.sp,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold,
                    color = crt.text
                )

                OutlinedTextField(
                    value = staSsid,
                    onValueChange = {
                        staSsid = it
                        updateWifi()
                    },
                    label = { Text("Home Router SSID") },
                    modifier = Modifier.fillMaxWidth()
                )

                OutlinedTextField(
                    value = staPass,
                    onValueChange = {
                        staPass = it
                        updateWifi()
                    },
                    label = { Text("Home Router Password") },
                    visualTransformation = if (showStaPass) VisualTransformation.None else PasswordVisualTransformation(),
                    trailingIcon = {
                        IconButton(onClick = { showStaPass = !showStaPass }) {
                            Icon(
                                imageVector = if (showStaPass) Icons.Default.VisibilityOff else Icons.Default.Visibility,
                                contentDescription = if (showStaPass) "Hide password" else "Show password",
                                tint = crt.muted
                            )
                        }
                    },
                    singleLine = true,
                    modifier = Modifier.fillMaxWidth()
                )
            }
        }
        }

        // Wi-Fi OTA Firmware Update Card
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .background(crt.surface, RoundedCornerShape(14.dp))
                .border(1.dp, crt.border, RoundedCornerShape(14.dp))
                .padding(14.dp)
        ) {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.SpaceBetween,
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Text(
                        text = "WI-FI OTA FIRMWARE UPDATE",
                        fontSize = 13.sp,
                        fontFamily = FontFamily.Monospace,
                        fontWeight = FontWeight.Bold,
                        color = crt.accent
                    )
                    PhosphorChip(
                        text = when {
                            isOtaUploading -> "${(otaProgress * 100).toInt()}%"
                            otaInfo?.supported == true -> "OTA READY"
                            otaInfo != null -> "NO SLOT"
                            else -> "IDLE"
                        },
                        color = when {
                            isOtaUploading -> crt.warning
                            otaInfo?.supported == true -> crt.accent
                            otaInfo != null -> crt.danger
                            else -> crt.muted
                        }
                    )
                }

                val info = otaInfo
                Text(
                    text = if (info != null && info.supported) {
                        "Running: ${info.runningPartition} -> Target: ${info.nextPartition} | Max: ${String.format("%.1f", info.maxSize / 1048576f)} MB | FW v${info.fwVersion}"
                    } else if (info != null) {
                        "Old non-OTA partition table. Flash once via USB Web Flasher to enable Wi-Fi OTA."
                    } else {
                        "Upload esp_voice_studio.bin directly over Wi-Fi (auto-rollback enabled). Do NOT upload merged.bin."
                    },
                    fontSize = 11.sp,
                    fontFamily = FontFamily.Monospace,
                    color = crt.textSoft
                )

                if (isOtaUploading) {
                    LinearProgressIndicator(
                        progress = { otaProgress },
                        color = crt.accent,
                        trackColor = crt.console,
                        modifier = Modifier
                            .fillMaxWidth()
                            .height(6.dp)
                    )
                }

                Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
                    PhosphorButton(
                        text = "Check Slot",
                        icon = Icons.Default.Refresh,
                        onClick = { viewModel.checkOtaInfo() },
                        enabled = !isOtaUploading,
                        modifier = Modifier.weight(1f)
                    )
                    PhosphorButton(
                        text = if (isOtaUploading) "Uploading..." else "Select .bin",
                        icon = Icons.Default.CloudUpload,
                        onClick = { otaPicker.launch(arrayOf("*/*")) },
                        isPrimary = true,
                        enabled = !isOtaUploading,
                        modifier = Modifier.weight(1f)
                    )
                }
            }
        }

        // Default Wiring Reference Table Card
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .background(crt.surface, RoundedCornerShape(14.dp))
                .border(1.dp, crt.border, RoundedCornerShape(14.dp))
                .padding(14.dp)
        ) {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text(
                    text = "HARDWARE WIRING REFERENCE TABLE",
                    fontSize = 13.sp,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold,
                    color = crt.accent
                )

                val wiringList = listOf(
                    "INMP441 VDD" to "3.3V (3V3)",
                    "INMP441 GND" to "GND",
                    "INMP441 L/R" to "GND (Left Channel)",
                    "INMP441 BCLK" to "GPIO 4",
                    "INMP441 WS" to "GPIO 5",
                    "INMP441 SD/DIN" to "GPIO 6",
                    "STATUS WS2812" to "GPIO 48",
                    "LIGHT SWITCH" to "GPIO 2",
                    "FAN CONTROL" to "GPIO 15",
                    "SERVO MOTOR" to "GPIO 14",
                    "PIEZO BUZZER" to "GPIO 16"
                )

                wiringList.forEach { (item, pinStr) ->
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.SpaceBetween,
                        modifier = Modifier.fillMaxWidth()
                    ) {
                        Text(text = item, fontSize = 12.sp, color = crt.textSoft)
                        PhosphorChip(text = pinStr, color = crt.accent)
                    }
                    HorizontalDivider(color = crt.border.copy(alpha = 0.5f))
                }

                Spacer(modifier = Modifier.height(4.dp))

                Row(verticalAlignment = Alignment.Top) {
                    Icon(imageVector = Icons.Default.Warning, contentDescription = null, tint = crt.danger, modifier = Modifier.size(18.dp))
                    Spacer(modifier = Modifier.width(6.dp))
                    Text(
                        text = "CRITICAL WARNING: NEVER use GPIOs 26..37 on ESP32-S3! They are reserved for internal SPI Flash / Octal PSRAM.",
                        fontSize = 11.sp,
                        fontFamily = FontFamily.Monospace,
                        color = crt.danger
                    )
                }
            }
        }

        Box(
            modifier = Modifier
                .fillMaxWidth()
                .padding(top = 8.dp, bottom = 32.dp),
            contentAlignment = Alignment.Center
        ) {
            Text(
                text = "CREATED BY ABHISHEK",
                fontSize = 11.sp,
                fontFamily = FontFamily.Monospace,
                fontWeight = FontWeight.Bold,
                color = crt.accent.copy(alpha = 0.7f)
            )
        }
    }
}
