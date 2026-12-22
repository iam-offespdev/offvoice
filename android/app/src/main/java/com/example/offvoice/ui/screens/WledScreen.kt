package com.example.offvoice.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.AutoAwesome
import androidx.compose.material.icons.filled.GraphicEq
import androidx.compose.material.icons.filled.PowerSettingsNew
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Save
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.example.offvoice.data.model.LedUpdateRequest
import com.example.offvoice.data.model.WLED_EFFECT_NAMES
import com.example.offvoice.ui.MainViewModel
import com.example.offvoice.ui.components.PhosphorButton
import com.example.offvoice.ui.components.PhosphorChip
import com.example.offvoice.ui.theme.LocalCrtColors

private data class ColorPreset(val label: String, val r: Int, val g: Int, val b: Int)

private val WLED_COLOR_PRESETS = listOf(
    ColorPreset("Emerald", 0, 255, 136),
    ColorPreset("Cyan", 0, 224, 255),
    ColorPreset("Blue", 40, 120, 255),
    ColorPreset("Purple", 180, 60, 255),
    ColorPreset("Magenta", 255, 40, 160),
    ColorPreset("Red", 255, 32, 32),
    ColorPreset("Amber", 255, 150, 0),
    ColorPreset("Warm", 255, 200, 130),
    ColorPreset("White", 255, 255, 255)
)

@Composable
fun WledScreen(
    viewModel: MainViewModel,
    modifier: Modifier = Modifier
) {
    val crt = LocalCrtColors.current
    val focusManager = LocalFocusManager.current

    val ledState by viewModel.ledState.collectAsState()
    val ledLoadVersion by viewModel.ledLoadVersion.collectAsState()
    val isApplying by viewModel.isLedApplying.collectAsState()
    val isSaving by viewModel.isSaving.collectAsState()
    val isConnected by viewModel.isConnected.collectAsState()

    var power by remember(ledLoadVersion) { mutableStateOf(ledState?.power ?: false) }
    var pinText by remember(ledLoadVersion) { mutableStateOf((ledState?.pin ?: 48).toString()) }
    var numLedsText by remember(ledLoadVersion) { mutableStateOf((ledState?.numLeds ?: 1).toString()) }
    var effect by remember(ledLoadVersion) { mutableIntStateOf(ledState?.effect ?: 5) }
    var brightness by remember(ledLoadVersion) { mutableIntStateOf(ledState?.brightness ?: 140) }
    var speed by remember(ledLoadVersion) { mutableIntStateOf(ledState?.speed ?: 128) }
    var intensity by remember(ledLoadVersion) { mutableIntStateOf(ledState?.intensity ?: 128) }
    var r by remember(ledLoadVersion) { mutableIntStateOf(ledState?.r ?: 0) }
    var g by remember(ledLoadVersion) { mutableIntStateOf(ledState?.g ?: 255) }
    var b by remember(ledLoadVersion) { mutableIntStateOf(ledState?.b ?: 136) }
    var musicSync by remember(ledLoadVersion) { mutableStateOf(ledState?.musicSync ?: false) }
    var musicGain by remember(ledLoadVersion) { mutableIntStateOf(ledState?.musicGain ?: 100) }
    var fxFilter by remember { mutableStateOf("ALL") } // ALL, FX, MUSIC

    // Fetch latest LED state once when entering the screen
    LaunchedEffect(Unit) {
        viewModel.refreshLedState()
    }

    val pin = pinText.toIntOrNull() ?: -1
    val numLeds = numLedsText.toIntOrNull() ?: 0
    val isPinReserved = pin in 26..37
    val isPinInvalid = pin !in 0..48 || isPinReserved
    val isNumLedsInvalid = numLeds !in 1..300
    val hardwareValid = !isPinInvalid && !isNumLedsInvalid

    fun currentRequest(overridePower: Boolean = power): LedUpdateRequest = LedUpdateRequest(
        power = overridePower,
        pin = pin.coerceIn(0, 48),
        numLeds = numLeds.coerceIn(1, 300),
        brightness = brightness,
        effect = effect,
        speed = speed,
        intensity = intensity,
        r = r,
        g = g,
        b = b,
        r2 = ledState?.r2 ?: 0,
        g2 = ledState?.g2 ?: 0,
        b2 = ledState?.b2 ?: 255,
        musicSync = musicSync,
        musicGain = musicGain
    )

    val audio = ledState?.audio
    val activeColor = Color(android.graphics.Color.rgb(r, g, b))
    val activeHex = String.format("#%02X%02X%02X", r, g, b)
    val fxList = remember(ledState?.effects) {
        val remote = ledState?.effects
        if (!remote.isNullOrEmpty()) remote else WLED_EFFECT_NAMES
    }
    val filteredEffects = remember(fxList, fxFilter) {
        fxList.mapIndexed { idx, name -> idx to name }.filter { (_, name) ->
            when (fxFilter) {
                "MUSIC" -> name.startsWith("Music", ignoreCase = true)
                "FX" -> !name.startsWith("Music", ignoreCase = true)
                else -> true
            }
        }
    }

    LazyColumn(
        contentPadding = PaddingValues(16.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp),
        modifier = modifier.fillMaxSize()
    ) {
        // 1. Power & Live Status Card
        item {
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(crt.surface, RoundedCornerShape(14.dp))
                    .border(
                        1.dp,
                        if (power) crt.accent.copy(alpha = 0.55f) else crt.border,
                        RoundedCornerShape(14.dp)
                    )
                    .padding(14.dp)
            ) {
                Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.SpaceBetween,
                        modifier = Modifier.fillMaxWidth()
                    ) {
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(10.dp),
                            modifier = Modifier.weight(1f)
                        ) {
                            Box(
                                modifier = Modifier
                                    .size(38.dp)
                                    .clip(RoundedCornerShape(10.dp))
                                    .background(if (power) activeColor.copy(alpha = 0.25f) else crt.console)
                                    .border(1.dp, if (power) activeColor else crt.border, RoundedCornerShape(10.dp)),
                                contentAlignment = Alignment.Center
                            ) {
                                Icon(
                                    imageVector = Icons.Default.AutoAwesome,
                                    contentDescription = null,
                                    tint = if (power) activeColor else crt.muted,
                                    modifier = Modifier.size(20.dp)
                                )
                            }
                            Column {
                                Text(
                                    text = "WLED EFFECTS STUDIO",
                                    fontSize = 13.sp,
                                    fontFamily = FontFamily.Monospace,
                                    fontWeight = FontWeight.Bold,
                                    color = crt.accent
                                )
                                Text(
                                    text = "${fxList.getOrElse(effect) { "Effect #$effect" }} · $activeHex",
                                    fontSize = 11.sp,
                                    fontFamily = FontFamily.Monospace,
                                    color = crt.textSoft,
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis
                                )
                            }
                        }

                        IconButton(
                            onClick = { viewModel.refreshLedState() },
                            enabled = !isApplying
                        ) {
                            Icon(
                                imageVector = Icons.Default.Refresh,
                                contentDescription = "Refresh LED state",
                                tint = crt.textSoft
                            )
                        }
                    }

                    Row(
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                        modifier = Modifier.fillMaxWidth()
                    ) {
                        PhosphorButton(
                            text = if (power) "Power: ON" else "Power: OFF",
                            icon = Icons.Default.PowerSettingsNew,
                            onClick = {
                                val next = !power
                                power = next
                                if (hardwareValid) {
                                    viewModel.applyLedState(currentRequest(overridePower = next), silent = true)
                                }
                            },
                            isPrimary = power,
                            danger = !power,
                            modifier = Modifier.weight(1f)
                        )
                        PhosphorButton(
                            text = if (isApplying) "Syncing..." else "Apply Live",
                            onClick = { viewModel.applyLedState(currentRequest()) },
                            isPrimary = true,
                            enabled = !isApplying && hardwareValid,
                            modifier = Modifier.weight(1f)
                        )
                    }

                    if (!isConnected) {
                        Text(
                            text = "Device offline — connect over Wi-Fi or USB to control LEDs live.",
                            fontSize = 11.sp,
                            fontFamily = FontFamily.Monospace,
                            color = crt.warning
                        )
                    }
                }
            }
        }

        // 2. Music Sync & Live Audio Bands Card
        item {
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(crt.surface, RoundedCornerShape(14.dp))
                    .border(
                        1.dp,
                        if (musicSync) crt.accent.copy(alpha = 0.4f) else crt.border,
                        RoundedCornerShape(14.dp)
                    )
                    .padding(14.dp)
            ) {
                Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.SpaceBetween,
                        modifier = Modifier.fillMaxWidth()
                    ) {
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(8.dp)
                        ) {
                            Icon(
                                imageVector = Icons.Default.GraphicEq,
                                contentDescription = null,
                                tint = if (musicSync) crt.accent else crt.muted,
                                modifier = Modifier.size(18.dp)
                            )
                            Column {
                                Text(
                                    text = "MUSIC SYNC (INMP441)",
                                    fontSize = 12.sp,
                                    fontFamily = FontFamily.Monospace,
                                    fontWeight = FontWeight.Bold,
                                    color = if (musicSync) crt.accent else crt.text
                                )
                                Text(
                                    text = "Modulates any effect with live mic bands",
                                    fontSize = 11.sp,
                                    color = crt.muted
                                )
                            }
                        }
                        Switch(
                            checked = musicSync,
                            onCheckedChange = { enabled ->
                                musicSync = enabled
                                if (hardwareValid) {
                                    viewModel.applyLedState(
                                        currentRequest().copy(musicSync = enabled),
                                        silent = true
                                    )
                                }
                            },
                            colors = SwitchDefaults.colors(
                                checkedThumbColor = crt.accent,
                                checkedTrackColor = crt.accent.copy(alpha = 0.3f),
                                uncheckedThumbColor = crt.muted,
                                uncheckedTrackColor = crt.console
                            )
                        )
                    }

                    // Live Band Level Meters (VOL / BASS / MID / TREBLE)
                    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                        AudioBandBar(label = "VOL", value = audio?.vol ?: 0, color = crt.accent)
                        AudioBandBar(label = "BASS", value = audio?.bass ?: 0, color = Color(0xFFFF5F6D))
                        AudioBandBar(label = "MID", value = audio?.mid ?: 0, color = Color(0xFFF5B942))
                        AudioBandBar(label = "TREB", value = audio?.treble ?: 0, color = Color(0xFF38E0FF))
                    }

                    Text(
                        text = "MUSIC GAIN: $musicGain%",
                        fontSize = 11.sp,
                        fontFamily = FontFamily.Monospace,
                        color = crt.textSoft
                    )
                    Slider(
                        value = musicGain.toFloat(),
                        onValueChange = { musicGain = it.toInt() },
                        onValueChangeFinished = {
                            if (hardwareValid) viewModel.applyLedState(currentRequest(), silent = true)
                        },
                        valueRange = 10f..400f,
                        colors = SliderDefaults.colors(thumbColor = crt.accent, activeTrackColor = crt.accent)
                    )
                }
            }
        }

        // 3. Effects Picker Card (17 Built-in Effects)
        item {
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
                            text = "EFFECTS (${fxList.size})",
                            fontSize = 12.sp,
                            fontFamily = FontFamily.Monospace,
                            fontWeight = FontWeight.Bold,
                            color = crt.text
                        )
                        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                            listOf("ALL", "FX", "MUSIC").forEach { f ->
                                val selected = fxFilter == f
                                Box(
                                    modifier = Modifier
                                        .clip(RoundedCornerShape(6.dp))
                                        .background(if (selected) crt.accent.copy(alpha = 0.2f) else crt.console)
                                        .border(1.dp, if (selected) crt.accent else crt.border, RoundedCornerShape(6.dp))
                                        .clickable { fxFilter = f }
                                        .padding(horizontal = 8.dp, vertical = 4.dp)
                                ) {
                                    Text(
                                        text = f,
                                        fontSize = 10.sp,
                                        fontFamily = FontFamily.Monospace,
                                        fontWeight = if (selected) FontWeight.Bold else FontWeight.Normal,
                                        color = if (selected) crt.accent else crt.muted
                                    )
                                }
                            }
                        }
                    }

                    val rows = filteredEffects.chunked(2)
                    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        rows.forEach { pair ->
                            Row(
                                horizontalArrangement = Arrangement.spacedBy(8.dp),
                                modifier = Modifier.fillMaxWidth()
                            ) {
                                pair.forEach { (idx, name) ->
                                    val selected = idx == effect
                                    val isMusic = name.startsWith("Music", ignoreCase = true)
                                    Box(
                                        modifier = Modifier
                                            .weight(1f)
                                            .clip(RoundedCornerShape(10.dp))
                                            .background(if (selected) crt.accent.copy(alpha = 0.16f) else crt.console)
                                            .border(
                                                1.dp,
                                                if (selected) crt.accent else crt.border,
                                                RoundedCornerShape(10.dp)
                                            )
                                            .clickable {
                                                effect = idx
                                                power = true
                                                if (hardwareValid) {
                                                    viewModel.applyLedState(
                                                        currentRequest(overridePower = true).copy(effect = idx),
                                                        silent = true
                                                    )
                                                }
                                            }
                                            .padding(horizontal = 10.dp, vertical = 9.dp)
                                    ) {
                                        Row(
                                            verticalAlignment = Alignment.CenterVertically,
                                            horizontalArrangement = Arrangement.SpaceBetween,
                                            modifier = Modifier.fillMaxWidth()
                                        ) {
                                            Column(modifier = Modifier.weight(1f)) {
                                                Text(
                                                    text = String.format("%02d", idx),
                                                    fontSize = 10.sp,
                                                    fontFamily = FontFamily.Monospace,
                                                    color = if (selected) crt.accent else crt.muted
                                                )
                                                Text(
                                                    text = name.removePrefix("Music: "),
                                                    fontSize = 11.sp,
                                                    fontWeight = if (selected) FontWeight.Bold else FontWeight.Medium,
                                                    color = if (selected) crt.text else crt.textSoft,
                                                    maxLines = 1,
                                                    overflow = TextOverflow.Ellipsis
                                                )
                                            }
                                            if (isMusic) {
                                                PhosphorChip(text = "MIC", color = crt.warning)
                                            }
                                        }
                                    }
                                }
                                if (pair.size == 1) {
                                    Spacer(modifier = Modifier.weight(1f))
                                }
                            }
                        }
                    }
                }
            }
        }

        // 4. Color & Effect Parameters Card
        item {
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(crt.surface, RoundedCornerShape(14.dp))
                    .border(1.dp, crt.border, RoundedCornerShape(14.dp))
                    .padding(14.dp)
            ) {
                Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.SpaceBetween,
                        modifier = Modifier.fillMaxWidth()
                    ) {
                        Text(
                            text = "COLOR & PARAMETERS",
                            fontSize = 12.sp,
                            fontFamily = FontFamily.Monospace,
                            fontWeight = FontWeight.Bold,
                            color = crt.text
                        )
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(6.dp)
                        ) {
                            Text(
                                text = activeHex,
                                fontSize = 11.sp,
                                fontFamily = FontFamily.Monospace,
                                color = crt.textSoft
                            )
                            Box(
                                modifier = Modifier
                                    .size(28.dp, 18.dp)
                                    .background(activeColor, RoundedCornerShape(4.dp))
                                    .border(1.dp, crt.border, RoundedCornerShape(4.dp))
                            )
                        }
                    }

                    // Quick color presets
                    Row(
                        horizontalArrangement = Arrangement.SpaceBetween,
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(vertical = 4.dp)
                    ) {
                        WLED_COLOR_PRESETS.forEach { preset ->
                            val isSelected = r == preset.r && g == preset.g && b == preset.b
                            Box(
                                modifier = Modifier
                                    .size(28.dp)
                                    .clip(CircleShape)
                                    .background(Color(android.graphics.Color.rgb(preset.r, preset.g, preset.b)))
                                    .border(
                                        width = if (isSelected) 2.5.dp else 1.dp,
                                        color = if (isSelected) crt.text else crt.border,
                                        shape = CircleShape
                                    )
                                    .clickable {
                                        r = preset.r
                                        g = preset.g
                                        b = preset.b
                                        if (hardwareValid) {
                                            viewModel.applyLedState(
                                                currentRequest().copy(r = preset.r, g = preset.g, b = preset.b),
                                                silent = true
                                            )
                                        }
                                    }
                            )
                        }
                    }

                    Text(text = "BRIGHTNESS: $brightness / 255", fontSize = 11.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    Slider(
                        value = brightness.toFloat(),
                        onValueChange = { brightness = it.toInt() },
                        onValueChangeFinished = {
                            if (hardwareValid) viewModel.applyLedState(currentRequest(), silent = true)
                        },
                        valueRange = 0f..255f,
                        colors = SliderDefaults.colors(thumbColor = crt.accent, activeTrackColor = crt.accent)
                    )

                    Text(text = "SPEED: $speed / 255", fontSize = 11.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    Slider(
                        value = speed.toFloat(),
                        onValueChange = { speed = it.toInt() },
                        onValueChangeFinished = {
                            if (hardwareValid) viewModel.applyLedState(currentRequest(), silent = true)
                        },
                        valueRange = 0f..255f,
                        colors = SliderDefaults.colors(thumbColor = crt.accent, activeTrackColor = crt.accent)
                    )

                    Text(text = "INTENSITY: $intensity / 255", fontSize = 11.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    Slider(
                        value = intensity.toFloat(),
                        onValueChange = { intensity = it.toInt() },
                        onValueChangeFinished = {
                            if (hardwareValid) viewModel.applyLedState(currentRequest(), silent = true)
                        },
                        valueRange = 0f..255f,
                        colors = SliderDefaults.colors(thumbColor = crt.accent, activeTrackColor = crt.accent)
                    )

                    HorizontalDivider(color = crt.border, modifier = Modifier.padding(vertical = 4.dp))
                    Text(text = "R: $r  ·  G: $g  ·  B: $b", fontSize = 11.sp, fontFamily = FontFamily.Monospace, color = crt.muted)
                    Slider(
                        value = r.toFloat(),
                        onValueChange = { r = it.toInt() },
                        onValueChangeFinished = { if (hardwareValid) viewModel.applyLedState(currentRequest(), silent = true) },
                        valueRange = 0f..255f,
                        colors = SliderDefaults.colors(thumbColor = Color(0xFFFF5F6D), activeTrackColor = Color(0xFFFF5F6D))
                    )
                    Slider(
                        value = g.toFloat(),
                        onValueChange = { g = it.toInt() },
                        onValueChangeFinished = { if (hardwareValid) viewModel.applyLedState(currentRequest(), silent = true) },
                        valueRange = 0f..255f,
                        colors = SliderDefaults.colors(thumbColor = Color(0xFF34F586), activeTrackColor = Color(0xFF34F586))
                    )
                    Slider(
                        value = b.toFloat(),
                        onValueChange = { b = it.toInt() },
                        onValueChangeFinished = { if (hardwareValid) viewModel.applyLedState(currentRequest(), silent = true) },
                        valueRange = 0f..255f,
                        colors = SliderDefaults.colors(thumbColor = Color(0xFF38E0FF), activeTrackColor = Color(0xFF38E0FF))
                    )
                }
            }
        }

        // 5. Strip Hardware & Persist Config Card
        item {
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .background(crt.surface, RoundedCornerShape(14.dp))
                    .border(1.dp, crt.border, RoundedCornerShape(14.dp))
                    .padding(14.dp)
            ) {
                Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                    Text(
                        text = "STRIP HARDWARE",
                        fontSize = 12.sp,
                        fontFamily = FontFamily.Monospace,
                        fontWeight = FontWeight.Bold,
                        color = crt.text
                    )
                    Row(horizontalArrangement = Arrangement.spacedBy(10.dp), modifier = Modifier.fillMaxWidth()) {
                        OutlinedTextField(
                            value = pinText,
                            onValueChange = { input ->
                                if (input.isEmpty() || input.all { it.isDigit() }) pinText = input.take(2)
                            },
                            label = { Text("Data GPIO") },
                            singleLine = true,
                            isError = isPinInvalid,
                            supportingText = {
                                if (isPinReserved) Text("Reserved 26–37", color = crt.danger)
                                else if (isPinInvalid) Text("0..48 only", color = crt.danger)
                                else Text("Avoid 26–37", color = crt.muted)
                            },
                            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number, imeAction = ImeAction.Done),
                            keyboardActions = KeyboardActions(onDone = { focusManager.clearFocus() }),
                            modifier = Modifier.weight(1f),
                            colors = OutlinedTextFieldDefaults.colors(
                                focusedBorderColor = crt.accent,
                                unfocusedBorderColor = crt.border
                            )
                        )
                        OutlinedTextField(
                            value = numLedsText,
                            onValueChange = { input ->
                                if (input.isEmpty() || input.all { it.isDigit() }) numLedsText = input.take(3)
                            },
                            label = { Text("LED Count") },
                            singleLine = true,
                            isError = isNumLedsInvalid,
                            supportingText = {
                                if (isNumLedsInvalid) Text("1..300 only", color = crt.danger)
                                else Text("WS2812 (1–300)", color = crt.muted)
                            },
                            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number, imeAction = ImeAction.Done),
                            keyboardActions = KeyboardActions(onDone = { focusManager.clearFocus() }),
                            modifier = Modifier.weight(1f),
                            colors = OutlinedTextFieldDefaults.colors(
                                focusedBorderColor = crt.accent,
                                unfocusedBorderColor = crt.border
                            )
                        )
                    }

                    PhosphorButton(
                        text = if (isSaving) "Saving..." else "Save & Persist to Flash",
                        icon = Icons.Default.Save,
                        onClick = { viewModel.saveLedToConfig(currentRequest()) },
                        isPrimary = true,
                        enabled = hardwareValid && !isSaving && !isApplying,
                        modifier = Modifier.fillMaxWidth()
                    )
                    Text(
                        text = "Tip: Voice commands like 'rainbow lights', 'fire effect', 'music sync on', and 'party mode' control this strip hands-free.",
                        fontSize = 11.sp,
                        color = crt.muted
                    )
                }
            }
        }

        item {
            Spacer(modifier = Modifier.height(24.dp))
        }
    }
}

@Composable
private fun AudioBandBar(
    label: String,
    value: Int,
    color: Color
) {
    val crt = LocalCrtColors.current
    val frac = (value / 255f).coerceIn(0f, 1f)
    Row(
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
        modifier = Modifier.fillMaxWidth()
    ) {
        Text(
            text = label,
            fontSize = 10.sp,
            fontFamily = FontFamily.Monospace,
            fontWeight = FontWeight.Bold,
            color = crt.textSoft,
            modifier = Modifier.width(34.dp)
        )
        Box(
            modifier = Modifier
                .weight(1f)
                .height(8.dp)
                .clip(RoundedCornerShape(4.dp))
                .background(crt.console)
                .border(1.dp, crt.border, RoundedCornerShape(4.dp))
        ) {
            Box(
                modifier = Modifier
                    .fillMaxHeight()
                    .fillMaxWidth(frac)
                    .background(color, RoundedCornerShape(4.dp))
            )
        }
        Text(
            text = String.format("%3d", value.coerceIn(0, 255)),
            fontSize = 10.sp,
            fontFamily = FontFamily.Monospace,
            color = crt.muted,
            modifier = Modifier.width(26.dp)
        )
    }
}
