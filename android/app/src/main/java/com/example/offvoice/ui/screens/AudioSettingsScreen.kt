package com.example.offvoice.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Info
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Save
import androidx.compose.material.icons.filled.Warning
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.example.offvoice.data.model.ActionConfig
import com.example.offvoice.data.model.MicConfig
import com.example.offvoice.data.model.SrConfig
import com.example.offvoice.ui.MainViewModel
import com.example.offvoice.ui.components.PhosphorButton
import com.example.offvoice.ui.components.PhosphorChip
import com.example.offvoice.ui.theme.LocalCrtColors
import kotlin.math.roundToInt

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun AudioSettingsScreen(
    viewModel: MainViewModel,
    modifier: Modifier = Modifier
) {
    val crt = LocalCrtColors.current
    val configState by viewModel.editedConfig.collectAsState()
    val configLoadVersion by viewModel.configLoadVersion.collectAsState()
    val validationRes by viewModel.validationResult.collectAsState()
    val isSaving by viewModel.isSaving.collectAsState()
    val hasUnsaved by viewModel.hasUnsavedChanges.collectAsState()

    var showRebootConfirm by remember { mutableStateOf(false) }
    var showResetConfirm by remember { mutableStateOf(false) }

    val currentConfig = configState
    if (currentConfig == null) {
        Column(
            modifier = modifier
                .fillMaxSize()
                .padding(24.dp),
            verticalArrangement = Arrangement.Center,
            horizontalAlignment = Alignment.CenterHorizontally
        ) {
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(crt.surface, RoundedCornerShape(14.dp))
                    .border(1.dp, crt.border, RoundedCornerShape(14.dp))
                    .padding(20.dp),
                contentAlignment = Alignment.Center
            ) {
                Column(
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.spacedBy(12.dp)
                ) {
                    Text(
                        text = "CONFIG NOT LOADED",
                        fontSize = 14.sp,
                        fontFamily = FontFamily.Monospace,
                        fontWeight = FontWeight.Bold,
                        color = crt.accent
                    )
                    Text(
                        text = "Connect to VoiceStudio-XXXX Wi-Fi or plug in USB OTG, then retry.",
                        fontSize = 12.sp,
                        color = crt.textSoft
                    )
                    PhosphorButton(
                        text = "Retry Connection",
                        icon = Icons.Default.Refresh,
                        onClick = { viewModel.refreshConfig() },
                        isPrimary = true
                    )
                }
            }
        }
        return
    }

    var deviceName by remember(configLoadVersion) { mutableStateOf(currentConfig.deviceName) }
    var bclkText by remember(configLoadVersion) { mutableStateOf(currentConfig.mic.bclk.toString()) }
    var wsText by remember(configLoadVersion) { mutableStateOf(currentConfig.mic.ws.toString()) }
    var dinText by remember(configLoadVersion) { mutableStateOf(currentConfig.mic.din.toString()) }
    var gainPct by remember(configLoadVersion) { mutableIntStateOf(currentConfig.mic.gainPct) }

    var listenTimeoutMs by remember(configLoadVersion) { mutableIntStateOf(currentConfig.sr.listenTimeoutMs) }
    var minProb by remember(configLoadVersion) { mutableFloatStateOf(currentConfig.sr.minProb) }
    var continuous by remember(configLoadVersion) { mutableStateOf(currentConfig.sr.continuous) }
    var wakeMode by remember(configLoadVersion) { mutableIntStateOf(currentConfig.sr.wakeMode) }

    var statusLedPinText by remember(configLoadVersion) { mutableStateOf(currentConfig.sr.statusLedPin.toString()) }
    var statusLedType by remember(configLoadVersion) { mutableStateOf(currentConfig.sr.statusLedType) }
    var buzzerPinText by remember(configLoadVersion) { mutableStateOf(currentConfig.sr.buzzerPin.toString()) }
    var chimeEnabled by remember(configLoadVersion) { mutableStateOf(currentConfig.sr.chimeEnabled) }

    var expandedLedDropdown by remember { mutableStateOf(false) }

    val bclk = bclkText.toIntOrNull() ?: -1
    val ws = wsText.toIntOrNull() ?: -1
    val din = dinText.toIntOrNull() ?: -1
    val statusLedPin = statusLedPinText.toIntOrNull() ?: -2
    val buzzerPin = buzzerPinText.toIntOrNull() ?: -2

    val updateCurrent = {
        val latest = viewModel.editedConfig.value ?: currentConfig
        val newMic = MicConfig(bclk = bclk, ws = ws, din = din, gainPct = gainPct)
        val newSr = SrConfig(
            listenTimeoutMs = listenTimeoutMs,
            minProb = (minProb * 100).roundToInt() / 100f,
            continuous = continuous,
            wakeMode = wakeMode,
            statusLedPin = if (statusLedPin == -2) -1 else statusLedPin,
            statusLedType = statusLedType,
            buzzerPin = if (buzzerPin == -2) -1 else buzzerPin,
            chimeEnabled = chimeEnabled
        )
        viewModel.updateConfig(
            latest.copy(
                deviceName = deviceName,
                mic = newMic,
                sr = newSr
            )
        )
    }

    Column(
        modifier = modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(16.dp)
    ) {
        // Top Header with Save CTA
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween,
            modifier = Modifier.fillMaxWidth()
        ) {
            Text(
                text = "AUDIO & SPEECH RECOGNITION",
                fontSize = 15.sp,
                fontFamily = FontFamily.Monospace,
                fontWeight = FontWeight.Bold,
                color = crt.accent
            )

            PhosphorButton(
                text = when {
                    isSaving -> "Saving..."
                    hasUnsaved -> "Save*"
                    else -> "Save Settings"
                },
                icon = Icons.Default.Save,
                onClick = { viewModel.saveConfig() },
                isPrimary = true,
                enabled = !isSaving && validationRes.isValid
            )
        }

        // Quick Tuning Tip Card
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .background(crt.accent.copy(alpha = 0.08f), RoundedCornerShape(12.dp))
                .border(1.dp, crt.accent.copy(alpha = 0.25f), RoundedCornerShape(12.dp))
                .padding(12.dp)
        ) {
            Row(verticalAlignment = Alignment.Top) {
                Icon(
                    imageVector = Icons.Default.Info,
                    contentDescription = null,
                    tint = crt.accent,
                    modifier = Modifier.size(20.dp)
                )
                Spacer(modifier = Modifier.width(10.dp))
                Column {
                    Text(
                        text = "INMP441 MIC TUNING TIP",
                        fontSize = 12.sp,
                        fontFamily = FontFamily.Monospace,
                        fontWeight = FontWeight.Bold,
                        color = crt.accent
                    )
                    Spacer(modifier = Modifier.height(2.dp))
                    Text(
                        text = "Set Gain to 200% for standard desk distance (15-30cm). MultiNet7 phoneme recognition performs significantly better when phrases have 3 or more words (e.g. 'turn on red light' vs 'light on').",
                        fontSize = 12.sp,
                        color = crt.textSoft
                    )
                }
            }
        }

        // 1. Device & I2S Pinout Card
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .background(crt.surface, RoundedCornerShape(14.dp))
                .border(1.dp, crt.border, RoundedCornerShape(14.dp))
                .padding(14.dp)
        ) {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Text(
                    text = "1. DEVICE & I2S PINOUT",
                    fontSize = 13.sp,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold,
                    color = crt.text
                )

                OutlinedTextField(
                    value = deviceName,
                    onValueChange = {
                        deviceName = it
                        updateCurrent()
                    },
                    label = { Text("Device Name") },
                    modifier = Modifier.fillMaxWidth(),
                    colors = OutlinedTextFieldDefaults.colors(
                        focusedBorderColor = crt.accent,
                        unfocusedBorderColor = crt.border
                    )
                )

                Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
                    OutlinedTextField(
                        value = bclkText,
                        onValueChange = {
                            if (it.isEmpty() || it.all(Char::isDigit)) {
                                bclkText = it.take(2)
                                updateCurrent()
                            }
                        },
                        label = { Text("BCLK GPIO") },
                        singleLine = true,
                        modifier = Modifier.weight(1f),
                        isError = bclk in 26..37 || bclk !in 0..48
                    )
                    OutlinedTextField(
                        value = wsText,
                        onValueChange = {
                            if (it.isEmpty() || it.all(Char::isDigit)) {
                                wsText = it.take(2)
                                updateCurrent()
                            }
                        },
                        label = { Text("WS GPIO") },
                        singleLine = true,
                        modifier = Modifier.weight(1f),
                        isError = ws in 26..37 || ws !in 0..48
                    )
                    OutlinedTextField(
                        value = dinText,
                        onValueChange = {
                            if (it.isEmpty() || it.all(Char::isDigit)) {
                                dinText = it.take(2)
                                updateCurrent()
                            }
                        },
                        label = { Text("DIN GPIO") },
                        singleLine = true,
                        modifier = Modifier.weight(1f),
                        isError = din in 26..37 || din !in 0..48
                    )
                }
            }
        }

        // 2. Audio & Recognition Tuning Card
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .background(crt.surface, RoundedCornerShape(14.dp))
                .border(1.dp, crt.border, RoundedCornerShape(14.dp))
                .padding(14.dp)
        ) {
            Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
                Text(
                    text = "2. AUDIO & RECOGNITION TUNING",
                    fontSize = 13.sp,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold,
                    color = crt.text
                )

                // Mic Gain
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.SpaceBetween,
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Text(text = "MIC GAIN", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    PhosphorChip(text = "$gainPct%", color = crt.accent)
                }
                Slider(
                    value = gainPct.toFloat(),
                    onValueChange = {
                        gainPct = it.toInt()
                        updateCurrent()
                    },
                    valueRange = 10f..500f,
                    colors = SliderDefaults.colors(thumbColor = crt.accent, activeTrackColor = crt.accent)
                )

                // Listen Timeout
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.SpaceBetween,
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Text(text = "LISTEN TIMEOUT", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    PhosphorChip(text = "${listenTimeoutMs}ms", color = crt.textSoft)
                }
                Slider(
                    value = listenTimeoutMs.toFloat(),
                    onValueChange = {
                        listenTimeoutMs = it.toInt()
                        updateCurrent()
                    },
                    valueRange = 2000f..20000f,
                    colors = SliderDefaults.colors(thumbColor = crt.accent, activeTrackColor = crt.accent)
                )

                // Min Confidence Slider with Helper Badge
                val roundedProb = (minProb * 100).roundToInt() / 100f
                val confidenceBadgeText = when {
                    roundedProb < 0.18f -> "$roundedProb (Sensitive)"
                    roundedProb <= 0.25f -> "$roundedProb (Balanced)"
                    else -> "$roundedProb (Strict)"
                }
                val confidenceBadgeColor = when {
                    roundedProb < 0.18f -> crt.warning
                    roundedProb <= 0.25f -> crt.accent
                    else -> crt.textSoft
                }

                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.SpaceBetween,
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Text(text = "MIN CONFIDENCE (MIN_PROB)", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    PhosphorChip(text = confidenceBadgeText, color = confidenceBadgeColor)
                }
                Slider(
                    value = minProb,
                    onValueChange = {
                        minProb = it
                        updateCurrent()
                    },
                    valueRange = 0.05f..0.99f,
                    steps = 93,
                    colors = SliderDefaults.colors(thumbColor = crt.accent, activeTrackColor = crt.accent)
                )

                // Wake Sensitivity Toggle (Requires Reboot)
                Text(text = "WAKE WORD: ALEXA (SENSITIVITY)", fontSize = 11.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    modifier = Modifier.fillMaxWidth()
                ) {
                    PhosphorButton(
                        text = "Sensitive (90)",
                        onClick = {
                            wakeMode = 0
                            updateCurrent()
                        },
                        isPrimary = wakeMode == 0,
                        modifier = Modifier.weight(1f)
                    )
                    PhosphorButton(
                        text = "Strict (95)",
                        onClick = {
                            wakeMode = 1
                            updateCurrent()
                        },
                        isPrimary = wakeMode == 1,
                        modifier = Modifier.weight(1f)
                    )
                }

                // Continuous Listening Switch
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.SpaceBetween,
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Column {
                        Text(text = "CONTINUOUS LISTENING MODE", fontSize = 13.sp, fontWeight = FontWeight.SemiBold, color = crt.text)
                        Text(text = "Keep MultiNet active after commands without re-wake", fontSize = 11.sp, color = crt.muted)
                    }
                    Switch(
                        checked = continuous,
                        onCheckedChange = {
                            continuous = it
                            updateCurrent()
                        },
                        colors = SwitchDefaults.colors(
                            checkedThumbColor = crt.accent,
                            checkedTrackColor = crt.accent.copy(alpha = 0.3f)
                        )
                    )
                }
            }
        }

        // 3. Status Indicator Card
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .background(crt.surface, RoundedCornerShape(14.dp))
                .border(1.dp, crt.border, RoundedCornerShape(14.dp))
                .padding(14.dp)
        ) {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Text(
                    text = "3. STATUS LED & AUDIO CHIMES",
                    fontSize = 13.sp,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold,
                    color = crt.text
                )

                Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
                    OutlinedTextField(
                        value = statusLedPinText,
                        onValueChange = {
                            if (it.isEmpty() || it == "-" || it.matches(Regex("^-?\\d{1,2}$"))) {
                                statusLedPinText = it
                                updateCurrent()
                            }
                        },
                        label = { Text("LED GPIO (-1 off)") },
                        singleLine = true,
                        isError = statusLedPin != -1 && (statusLedPin in 26..37 || statusLedPin !in 0..48),
                        modifier = Modifier.weight(1f)
                    )

                    ExposedDropdownMenuBox(
                        expanded = expandedLedDropdown,
                        onExpandedChange = { expandedLedDropdown = !expandedLedDropdown },
                        modifier = Modifier.weight(1f)
                    ) {
                        OutlinedTextField(
                            value = statusLedType.uppercase(),
                            onValueChange = {},
                            readOnly = true,
                            singleLine = true,
                            label = { Text("LED Type") },
                            trailingIcon = {
                                ExposedDropdownMenuDefaults.TrailingIcon(expanded = expandedLedDropdown)
                            },
                            modifier = Modifier
                                .menuAnchor(ExposedDropdownMenuAnchorType.PrimaryNotEditable)
                                .fillMaxWidth()
                        )
                        ExposedDropdownMenu(
                            expanded = expandedLedDropdown,
                            onDismissRequest = { expandedLedDropdown = false },
                            containerColor = crt.surface2
                        ) {
                            listOf("ws2812", "gpio", "none").forEach { type ->
                                val isSelected = type == statusLedType
                                DropdownMenuItem(
                                    text = {
                                        Text(
                                            text = type.uppercase(),
                                            fontFamily = FontFamily.Monospace,
                                            fontWeight = if (isSelected) FontWeight.Bold else FontWeight.Normal,
                                            color = if (isSelected) crt.accent else crt.text
                                        )
                                    },
                                    onClick = {
                                        statusLedType = type
                                        expandedLedDropdown = false
                                        updateCurrent()
                                    },
                                    contentPadding = ExposedDropdownMenuDefaults.ItemContentPadding
                                )
                            }
                        }
                    }
                }

                HorizontalDivider(color = crt.border)
                Row(
                    horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically,
                    modifier = Modifier.fillMaxWidth()
                ) {
                    OutlinedTextField(
                        value = buzzerPinText,
                        onValueChange = {
                            if (it.isEmpty() || it == "-" || it.matches(Regex("^-?\\d{1,2}$"))) {
                                buzzerPinText = it
                                updateCurrent()
                            }
                        },
                        label = { Text("Buzzer GPIO (-1 off)") },
                        singleLine = true,
                        modifier = Modifier.weight(1f)
                    )
                    Spacer(modifier = Modifier.width(12.dp))
                    Column(horizontalAlignment = Alignment.End) {
                        Text("Chimes (Wake/OK/Err)", fontSize = 11.sp, color = crt.textSoft)
                        Switch(
                            checked = chimeEnabled,
                            onCheckedChange = {
                                chimeEnabled = it
                                updateCurrent()
                            }
                        )
                    }
                }
            }
        }

        // 3B. Multi-Output Status Feedback (WS2812 + Normal GPIO LED + 3-LED + Buzzer + Night Mode)
        var fbRgbEn by remember(configLoadVersion) { mutableStateOf(currentConfig.fb.rgbEn) }
        var fbRgbPin by remember(configLoadVersion) { mutableStateOf(currentConfig.fb.rgbPin.toString()) }
        var fbGpioEn by remember(configLoadVersion) { mutableStateOf(currentConfig.fb.gpioEn) }
        var fbGpioPin by remember(configLoadVersion) { mutableStateOf(currentConfig.fb.gpioPin.toString()) }
        var fbPinWake by remember(configLoadVersion) { mutableStateOf(currentConfig.fb.pinWake.toString()) }
        var fbPinListen by remember(configLoadVersion) { mutableStateOf(currentConfig.fb.pinListen.toString()) }
        var fbPinOk by remember(configLoadVersion) { mutableStateOf(currentConfig.fb.pinOk.toString()) }
        var fbBzEn by remember(configLoadVersion) { mutableStateOf(currentConfig.fb.buzzerEn) }
        var fbBzPin by remember(configLoadVersion) { mutableStateOf(currentConfig.fb.buzzerPin.toString()) }
        var fbNight by remember(configLoadVersion) { mutableStateOf(currentConfig.fb.nightMode) }
        var fbCw by remember(configLoadVersion) { mutableStateOf(currentConfig.fb.chimeWake) }
        var fbCo by remember(configLoadVersion) { mutableStateOf(currentConfig.fb.chimeOk) }
        var fbCe by remember(configLoadVersion) { mutableStateOf(currentConfig.fb.chimeErr) }
        var fbCt by remember(configLoadVersion) { mutableStateOf(currentConfig.fb.chimeTimeout) }

        val syncFb = {
            val latest = viewModel.editedConfig.value ?: currentConfig
            viewModel.updateConfig(
                latest.copy(
                    fb = latest.fb.copy(
                        rgbEn = fbRgbEn,
                        rgbPin = fbRgbPin.toIntOrNull() ?: -1,
                        gpioEn = fbGpioEn,
                        gpioPin = fbGpioPin.toIntOrNull() ?: -1,
                        pinWake = fbPinWake.toIntOrNull() ?: -1,
                        pinListen = fbPinListen.toIntOrNull() ?: -1,
                        pinOk = fbPinOk.toIntOrNull() ?: -1,
                        buzzerEn = fbBzEn,
                        buzzerPin = fbBzPin.toIntOrNull() ?: -1,
                        nightMode = fbNight,
                        chimeWake = fbCw,
                        chimeOk = fbCo,
                        chimeErr = fbCe,
                        chimeTimeout = fbCt
                    )
                )
            )
        }

        Box(
            modifier = Modifier
                .fillMaxWidth()
                .background(crt.surface, RoundedCornerShape(14.dp))
                .border(1.dp, crt.border, RoundedCornerShape(14.dp))
                .padding(14.dp)
        ) {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text(
                    text = "MULTI-OUTPUT FEEDBACK (COMBINE ANY!)",
                    fontSize = 12.sp,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold,
                    color = crt.accent
                )
                Row(horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                    OutlinedTextField(value = fbRgbPin, onValueChange = { fbRgbPin = it.take(3); syncFb() }, label = { Text("WS2812 Pin") }, singleLine = true, modifier = Modifier.weight(1f))
                    Spacer(Modifier.width(8.dp))
                    Switch(checked = fbRgbEn, onCheckedChange = { fbRgbEn = it; syncFb() })
                }
                Row(horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                    OutlinedTextField(value = fbGpioPin, onValueChange = { fbGpioPin = it.take(3); syncFb() }, label = { Text("Normal LED Pin") }, singleLine = true, modifier = Modifier.weight(1f))
                    Spacer(Modifier.width(8.dp))
                    Switch(checked = fbGpioEn, onCheckedChange = { fbGpioEn = it; syncFb() })
                }
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.fillMaxWidth()) {
                    OutlinedTextField(value = fbPinWake, onValueChange = { fbPinWake = it.take(3); syncFb() }, label = { Text("Wake") }, singleLine = true, modifier = Modifier.weight(1f))
                    OutlinedTextField(value = fbPinListen, onValueChange = { fbPinListen = it.take(3); syncFb() }, label = { Text("Listen") }, singleLine = true, modifier = Modifier.weight(1f))
                    OutlinedTextField(value = fbPinOk, onValueChange = { fbPinOk = it.take(3); syncFb() }, label = { Text("OK") }, singleLine = true, modifier = Modifier.weight(1f))
                }
                Row(horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                    OutlinedTextField(value = fbBzPin, onValueChange = { fbBzPin = it.take(3); syncFb() }, label = { Text("Buzzer Pin") }, singleLine = true, modifier = Modifier.weight(1f))
                    Spacer(Modifier.width(8.dp))
                    Switch(checked = fbBzEn, onCheckedChange = { fbBzEn = it; syncFb() })
                }
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.fillMaxWidth()) {
                    FilterChip(selected = fbCw, onClick = { fbCw = !fbCw; syncFb() }, label = { Text("Wake", fontSize = 10.sp) })
                    FilterChip(selected = fbCo, onClick = { fbCo = !fbCo; syncFb() }, label = { Text("OK", fontSize = 10.sp) })
                    FilterChip(selected = fbCe, onClick = { fbCe = !fbCe; syncFb() }, label = { Text("Err", fontSize = 10.sp) })
                    FilterChip(selected = fbCt, onClick = { fbCt = !fbCt; syncFb() }, label = { Text("T/O", fontSize = 10.sp) })
                }
                Row(horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                    Text("Night Mode (Dim RGB + Mute Buzzer)", fontSize = 11.sp, color = crt.textSoft)
                    Switch(checked = fbNight, onCheckedChange = { fbNight = it; syncFb() })
                }
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.fillMaxWidth()) {
                    PhosphorButton(text = "Wake", onClick = { viewModel.testAction(ActionConfig(type = "feedback", value = 1)) }, modifier = Modifier.weight(1f))
                    PhosphorButton(text = "OK", onClick = { viewModel.testAction(ActionConfig(type = "feedback", value = 3)) }, isPrimary = true, modifier = Modifier.weight(1f))
                    PhosphorButton(text = "Err", onClick = { viewModel.testAction(ActionConfig(type = "feedback", value = 4)) }, modifier = Modifier.weight(1f))
                }
            }
        }

        // 4. Voiceprint Lock (Speaker ID + Safe Auto-Learn)
        val spk by viewModel.speakerStatus.collectAsState()
        LaunchedEffect(Unit) { viewModel.refreshSpeaker() }
        var spkMode by remember(spk?.mode) { mutableIntStateOf(spk?.mode ?: 0) }
        var spkAuto by remember(spk?.autoLearn) { mutableStateOf(spk?.autoLearn ?: true) }
        var spkLock by remember(spk?.locked) { mutableStateOf(spk?.locked ?: false) }

        Box(
            modifier = Modifier
                .fillMaxWidth()
                .background(crt.surface, RoundedCornerShape(14.dp))
                .border(1.dp, crt.border, RoundedCornerShape(14.dp))
                .padding(14.dp)
        ) {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Row(
                    horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically,
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Text(
                        text = "4. VOICEPRINT LOCK",
                        fontSize = 13.sp,
                        fontFamily = FontFamily.Monospace,
                        fontWeight = FontWeight.Bold,
                        color = crt.accent
                    )
                    val curSpk = spk
                    Text(
                        text = if (curSpk?.enrolling == true) "SPEAK NOW..."
                        else if (curSpk != null && curSpk.enrolled) "${curSpk.samples}/${curSpk.targetSamples} · ${if (curSpk.lastScore > 0f) "${(curSpk.lastScore * 100).roundToInt()}%" else "--"}"
                        else "Guest (${curSpk?.samples ?: 0}/${curSpk?.targetSamples ?: 5})",
                        fontSize = 10.sp,
                        fontFamily = FontFamily.Monospace,
                        color = crt.textSoft
                    )
                }
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.fillMaxWidth()) {
                    listOf(0 to "Off (Guest)", 1 to "Medium", 2 to "Strict").forEach { (m, lbl) ->
                        FilterChip(
                            selected = spkMode == m,
                            onClick = { spkMode = m },
                            label = { Text(lbl, fontSize = 11.sp, fontFamily = FontFamily.Monospace) }
                        )
                    }
                }
                Row(horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                    Text("Auto-Learn (>=86% match)", fontSize = 12.sp, color = crt.textSoft)
                    Switch(checked = spkAuto, onCheckedChange = { spkAuto = it })
                }
                Row(horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                    Text("Lock / Freeze Profile", fontSize = 12.sp, color = crt.textSoft)
                    Switch(checked = spkLock, onCheckedChange = { spkLock = it })
                }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
                    PhosphorButton(text = "Enroll (${spk?.samples ?: 0}/5)", onClick = { viewModel.enrollSpeaker() }, isPrimary = true, modifier = Modifier.weight(1f))
                    PhosphorButton(text = "Apply", onClick = { viewModel.saveSpeaker(spkMode, spkAuto, spkLock) }, modifier = Modifier.weight(0.8f))
                    PhosphorButton(text = "Reset", onClick = { viewModel.resetSpeaker() }, modifier = Modifier.weight(0.75f))
                }
            }
        }

        // Maintenance Actions
        Row(
            horizontalArrangement = Arrangement.spacedBy(12.dp),
            modifier = Modifier.fillMaxWidth()
        ) {
            PhosphorButton(
                text = "Reboot ESP32",
                icon = Icons.Default.Refresh,
                onClick = { showRebootConfirm = true },
                modifier = Modifier.weight(1f)
            )
            PhosphorButton(
                text = "Factory Reset",
                icon = Icons.Default.Warning,
                onClick = { showResetConfirm = true },
                danger = true,
                modifier = Modifier.weight(1f)
            )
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

    // Reboot Dialog
    if (showRebootConfirm) {
        AlertDialog(
            onDismissRequest = { showRebootConfirm = false },
            containerColor = crt.surface,
            title = { Text("REBOOT ESP32-S3?", fontFamily = FontFamily.Monospace, color = crt.accent) },
            text = { Text("The device will restart. SoftAP or serial session will briefly disconnect.", color = crt.textSoft) },
            confirmButton = {
                TextButton(onClick = {
                    showRebootConfirm = false
                    viewModel.rebootDevice()
                }) {
                    Text("REBOOT NOW", fontFamily = FontFamily.Monospace, color = crt.accent)
                }
            },
            dismissButton = {
                TextButton(onClick = { showRebootConfirm = false }) {
                    Text("CANCEL", fontFamily = FontFamily.Monospace, color = crt.muted)
                }
            }
        )
    }

    // Reset Dialog
    if (showResetConfirm) {
        AlertDialog(
            onDismissRequest = { showResetConfirm = false },
            containerColor = crt.surface,
            title = { Text("FACTORY RESET CONFIG?", fontFamily = FontFamily.Monospace, color = crt.danger) },
            text = { Text("This will restore default commands and settings on the ESP32-S3.", color = crt.textSoft) },
            confirmButton = {
                TextButton(onClick = {
                    showResetConfirm = false
                    viewModel.resetConfig()
                }) {
                    Text("RESET DEFAULTS", fontFamily = FontFamily.Monospace, color = crt.danger)
                }
            },
            dismissButton = {
                TextButton(onClick = { showResetConfirm = false }) {
                    Text("CANCEL", fontFamily = FontFamily.Monospace, color = crt.muted)
                }
            }
        )
    }
}
