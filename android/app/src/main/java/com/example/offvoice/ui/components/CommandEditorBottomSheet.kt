package com.example.offvoice.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.example.offvoice.data.model.ActionConfig
import com.example.offvoice.data.model.CommandItem
import com.example.offvoice.data.model.ESPNOW_OPS
import com.example.offvoice.data.model.NodeConfig
import com.example.offvoice.data.model.WLED_EFFECT_NAMES
import com.example.offvoice.ui.theme.LocalCrtColors

private val ACTION_TYPES = listOf(
    "gpio_high" to "GPIO HIGH — Turn pin ON",
    "gpio_low" to "GPIO LOW — Turn pin OFF",
    "gpio_toggle" to "GPIO TOGGLE — Flip pin state",
    "gpio_pulse" to "GPIO PULSE — Timed ON pulse",
    "pwm" to "PWM — Brightness / speed %",
    "servo" to "SERVO — Set angle (0°–180°)",
    "buzzer" to "BUZZER — Tone freq & duration",
    "rgb" to "RGB — WS2812 LED strip color",
    "wled" to "WLED — Strip effect & music sync",
    "espnow" to "ESP-NOW — Remote ESP node wireless",
    "scene" to "SCENE — Multi-action macro",
    "log_only" to "LOG ONLY — Event feed only",
)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun CommandEditorBottomSheet(
    command: CommandItem?,
    availableNodes: List<NodeConfig> = emptyList(),
    onDismiss: () -> Unit,
    onSave: (CommandItem) -> Unit,
    onTest: (ActionConfig) -> Unit,
) {
    val crt = LocalCrtColors.current
    val focusManager = LocalFocusManager.current
    val sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)

    var phrase by remember(command) { mutableStateOf(command?.phrase ?: "") }
    var actionType by remember(command) { mutableStateOf(command?.action?.type ?: "gpio_high") }
    var pinText by remember(command) { mutableStateOf((command?.action?.pin ?: 2).toString()) }
    var value by remember(command) { mutableIntStateOf(command?.action?.value ?: 100) }
    var angle by remember(command) { mutableIntStateOf(command?.action?.angle ?: 0) }
    var freqHz by remember(command) { mutableIntStateOf(command?.action?.freqHz ?: 2000) }
    var durationMs by remember(command) { mutableIntStateOf(command?.action?.durationMs ?: 200) }
    var r by remember(command) { mutableIntStateOf(command?.action?.r ?: 0) }
    var g by remember(command) { mutableIntStateOf(command?.action?.g ?: 255) }
    var b by remember(command) { mutableIntStateOf(command?.action?.b ?: 0) }
    var numLeds by remember(command) { mutableIntStateOf(command?.action?.numLeds ?: 1) }
    var effect by remember(command) { mutableIntStateOf(command?.action?.effect ?: 5) }
    var speed by remember(command) { mutableIntStateOf(command?.action?.speed ?: 128) }
    var intensity by remember(command) { mutableIntStateOf(command?.action?.intensity ?: 128) }
    var musicSync by remember(command) { mutableStateOf(command?.action?.musicSync ?: false) }
    var espnowOp by remember(command) { mutableIntStateOf(command?.action?.op ?: 1) }
    var espnowNodeId by remember(command) { mutableIntStateOf(command?.action?.nodeId ?: 0) }

    var expandedDropdown by remember { mutableStateOf(false) }
    var expandedEffectDropdown by remember { mutableStateOf(false) }
    var expandedOpDropdown by remember { mutableStateOf(false) }
    var expandedNodeDropdown by remember { mutableStateOf(false) }

    val trimmedPhrase = phrase.trim()
    val pin = pinText.toIntOrNull() ?: if (actionType == "wled") -1 else -99

    // Client-side validation (avoid showing red error before the user starts typing)
    val isPinReserved = pin in 26..37
    val isPinInvalid = when (actionType) {
        "log_only", "scene" -> false
        "espnow" -> pin !in 0..48
        "wled" -> pin != -1 && (pin !in 0..48 || isPinReserved)
        else -> pin !in 0..48 || isPinReserved
    }
    val isMacInvalid = false
    val wordCount = trimmedPhrase.split("\\s+".toRegex()).count { it.isNotEmpty() }
    val isPhraseLengthInvalid = trimmedPhrase.length !in 2..63
    val isPhraseCharsInvalid = trimmedPhrase.isNotEmpty() && !trimmedPhrase.matches(Regex("^[a-zA-Z ]+$"))
    val showPhraseError = trimmedPhrase.isNotEmpty() && (isPhraseLengthInvalid || isPhraseCharsInvalid)

    ModalBottomSheet(
        onDismissRequest = onDismiss,
        sheetState = sheetState,
        containerColor = crt.surface,
        contentColor = crt.text,
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .navigationBarsPadding()
                .imePadding()
                .padding(horizontal = 20.dp, vertical = 10.dp)
                .verticalScroll(rememberScrollState()),
        ) {
            Text(
                text = if (command == null) "ADD VOICE COMMAND" else "EDIT VOICE COMMAND",
                fontSize = 16.sp,
                fontFamily = FontFamily.Monospace,
                fontWeight = FontWeight.Bold,
                color = crt.accent,
            )

            Spacer(modifier = Modifier.height(16.dp))

            // Phrase Input
            OutlinedTextField(
                value = phrase,
                onValueChange = { phrase = it },
                label = { Text("Voice Phrase (English)") },
                modifier = Modifier.fillMaxWidth(),
                singleLine = true,
                keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done),
                keyboardActions = KeyboardActions(onDone = { focusManager.clearFocus() }),
                isError = showPhraseError,
                supportingText = {
                    when {
                        trimmedPhrase.isEmpty() -> Text(
                            "Enter 2–63 English letters & spaces (3+ words best).",
                            color = crt.muted,
                        )
                        isPhraseCharsInvalid -> Text("Use English letters and spaces only.", color = crt.danger)
                        isPhraseLengthInvalid -> Text("Length must be 2..63 characters.", color = crt.danger)
                        wordCount < 3 -> Text("Tip: 3+ word phrases score higher on MultiNet7!", color = crt.warning)
                        else -> Text("Looks good!", color = crt.accent)
                    }
                },
                colors = OutlinedTextFieldDefaults.colors(
                    focusedBorderColor = crt.accent,
                    unfocusedBorderColor = crt.border,
                    focusedLabelColor = crt.accent,
                ),
            )

            Spacer(modifier = Modifier.height(12.dp))

            // Action Type ExposedDropdownMenuBox
            Text(text = "ACTION TYPE", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
            Spacer(modifier = Modifier.height(4.dp))
            ExposedDropdownMenuBox(
                expanded = expandedDropdown,
                onExpandedChange = { next ->
                    if (next) focusManager.clearFocus()
                    expandedDropdown = next
                },
                modifier = Modifier.fillMaxWidth(),
            ) {
                OutlinedTextField(
                    value = actionType.uppercase(),
                    onValueChange = {},
                    readOnly = true,
                    singleLine = true,
                    modifier = Modifier
                        .menuAnchor(ExposedDropdownMenuAnchorType.PrimaryNotEditable)
                        .fillMaxWidth(),
                    trailingIcon = { ExposedDropdownMenuDefaults.TrailingIcon(expanded = expandedDropdown) },
                    colors = OutlinedTextFieldDefaults.colors(
                        focusedBorderColor = crt.accent,
                        unfocusedBorderColor = crt.border,
                        focusedTextColor = crt.accent,
                        unfocusedTextColor = crt.text,
                    ),
                )
                ExposedDropdownMenu(
                    expanded = expandedDropdown,
                    onDismissRequest = { expandedDropdown = false },
                    containerColor = crt.surface2,
                ) {
                    ACTION_TYPES.forEach { (type, description) ->
                        val isSelected = type == actionType
                        DropdownMenuItem(
                            text = {
                                Text(
                                    text = description,
                                    fontFamily = FontFamily.Monospace,
                                    fontSize = 13.sp,
                                    fontWeight = if (isSelected) FontWeight.Bold else FontWeight.Normal,
                                    color = if (isSelected) crt.accent else crt.text,
                                )
                            },
                            onClick = {
                                actionType = type
                                if (type == "wled") {
                                    pinText = "-1"
                                    if (numLeds > 300) numLeds = 0
                                } else if (type == "scene") {
                                    value = 1
                                } else if (pinText == "-1") {
                                    pinText = "2"
                                }
                                expandedDropdown = false
                            },
                            contentPadding = ExposedDropdownMenuDefaults.ItemContentPadding,
                        )
                    }
                }
            }

            Spacer(modifier = Modifier.height(16.dp))

            // Dynamic Action Parameters
            if (actionType != "log_only" && actionType != "scene") {
                val pinLabel = if (actionType == "wled") {
                    "GPIO PIN (-1 = STRIP DEFAULT, BLOCK 26..37)"
                } else {
                    "GPIO PIN (0..48, BLOCK 26..37)"
                }
                Text(text = pinLabel, fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                Spacer(modifier = Modifier.height(4.dp))
                OutlinedTextField(
                    value = pinText,
                    onValueChange = { input ->
                        if (input.isEmpty() || (actionType == "wled" && input == "-") || input.all { it.isDigit() } || (actionType == "wled" && input.matches(Regex("^-?\\d{0,2}$")))) {
                            pinText = input.take(2)
                        }
                    },
                    keyboardOptions = KeyboardOptions(
                        keyboardType = if (actionType == "wled") KeyboardType.Text else KeyboardType.Number,
                        imeAction = ImeAction.Done,
                    ),
                    keyboardActions = KeyboardActions(onDone = { focusManager.clearFocus() }),
                    singleLine = true,
                    modifier = Modifier.fillMaxWidth(),
                    isError = isPinInvalid,
                    supportingText = {
                        if (actionType == "wled" && pin == -1) {
                            Text("Uses the configured WLED strip GPIO.", color = crt.accent)
                        } else if (pinText.isEmpty() || (actionType == "wled" && pinText == "-")) {
                            Text(if (actionType == "wled") "Enter -1 or 0..48." else "Enter a valid GPIO pin (0..48).", color = crt.danger)
                        } else if (isPinReserved) {
                            Text("GPIO $pin is RESERVED for ESP32-S3 Flash/Octal PSRAM!", color = crt.danger)
                        } else if (pin !in 0..48) {
                            Text("GPIO pin must be between 0 and 48.", color = crt.danger)
                        }
                    },
                    colors = OutlinedTextFieldDefaults.colors(
                        focusedBorderColor = crt.accent,
                        unfocusedBorderColor = crt.border,
                    ),
                )
                Spacer(modifier = Modifier.height(12.dp))
            }

            when (actionType) {
                "scene" -> {
                    Text(text = "SCENE ID (1–12, CONFIGURE IN NODES TAB)", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    Spacer(modifier = Modifier.height(4.dp))
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState())) {
                        for (sid in 1..6) {
                            FilterChip(
                                selected = value == sid,
                                onClick = { value = sid },
                                label = { Text("S$sid", fontFamily = FontFamily.Monospace, fontSize = 11.sp) }
                            )
                        }
                    }
                }
                "gpio_pulse" -> {
                    Text(text = "PULSE DURATION: ${durationMs}ms", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    Slider(
                        value = durationMs.toFloat(),
                        onValueChange = { durationMs = it.toInt() },
                        valueRange = 20f..10000f,
                        colors = SliderDefaults.colors(thumbColor = crt.accent, activeTrackColor = crt.accent),
                    )
                }
                "pwm" -> {
                    Text(text = "DUTY CYCLE: $value%", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    Slider(
                        value = value.toFloat(),
                        onValueChange = { value = it.toInt() },
                        valueRange = 0f..100f,
                        colors = SliderDefaults.colors(thumbColor = crt.accent, activeTrackColor = crt.accent),
                    )
                }
                "servo" -> {
                    Text(text = "SERVO ANGLE: $angle°", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    Slider(
                        value = angle.toFloat(),
                        onValueChange = { angle = it.toInt() },
                        valueRange = 0f..180f,
                        colors = SliderDefaults.colors(thumbColor = crt.accent, activeTrackColor = crt.accent),
                    )
                }
                "buzzer" -> {
                    Text(text = "FREQUENCY: ${freqHz}Hz", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    Slider(
                        value = freqHz.toFloat(),
                        onValueChange = { freqHz = it.toInt() },
                        valueRange = 100f..10000f,
                        colors = SliderDefaults.colors(thumbColor = crt.accent, activeTrackColor = crt.accent),
                    )
                    Spacer(modifier = Modifier.height(8.dp))
                    Text(text = "DURATION: ${durationMs}ms", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    Slider(
                        value = durationMs.toFloat(),
                        onValueChange = { durationMs = it.toInt() },
                        valueRange = 20f..10000f,
                        colors = SliderDefaults.colors(thumbColor = crt.accent, activeTrackColor = crt.accent),
                    )
                }
                "rgb" -> {
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.SpaceBetween,
                        modifier = Modifier.fillMaxWidth(),
                    ) {
                        val colorPreview = Color(android.graphics.Color.rgb(r, g, b))
                        val hexStr = String.format("#%02X%02X%02X", r, g, b)
                        Text(text = "RGB COLOR: $hexStr", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                        Box(
                            modifier = Modifier
                                .size(36.dp, 24.dp)
                                .background(colorPreview, RoundedCornerShape(6.dp))
                                .border(1.dp, crt.border, RoundedCornerShape(6.dp)),
                        )
                    }
                    Text(text = "R: $r", fontSize = 11.sp, color = crt.muted)
                    Slider(value = r.toFloat(), onValueChange = { r = it.toInt() }, valueRange = 0f..255f)
                    Text(text = "G: $g", fontSize = 11.sp, color = crt.muted)
                    Slider(value = g.toFloat(), onValueChange = { g = it.toInt() }, valueRange = 0f..255f)
                    Text(text = "B: $b", fontSize = 11.sp, color = crt.muted)
                    Slider(value = b.toFloat(), onValueChange = { b = it.toInt() }, valueRange = 0f..255f)

                    Text(text = "NUM LEDS: $numLeds", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    Slider(
                        value = numLeds.toFloat(),
                        onValueChange = { numLeds = it.toInt() },
                        valueRange = 1f..64f,
                        colors = SliderDefaults.colors(thumbColor = crt.accent, activeTrackColor = crt.accent),
                    )
                }
                "wled" -> {
                    Text(text = "WLED EFFECT", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    Spacer(modifier = Modifier.height(4.dp))
                    ExposedDropdownMenuBox(
                        expanded = expandedEffectDropdown,
                        onExpandedChange = { next ->
                            if (next) focusManager.clearFocus()
                            expandedEffectDropdown = next
                        },
                        modifier = Modifier.fillMaxWidth(),
                    ) {
                        OutlinedTextField(
                            value = "#$effect — ${WLED_EFFECT_NAMES.getOrElse(effect) { "Effect" }}",
                            onValueChange = {},
                            readOnly = true,
                            singleLine = true,
                            modifier = Modifier
                                .menuAnchor(ExposedDropdownMenuAnchorType.PrimaryNotEditable)
                                .fillMaxWidth(),
                            trailingIcon = { ExposedDropdownMenuDefaults.TrailingIcon(expanded = expandedEffectDropdown) },
                            colors = OutlinedTextFieldDefaults.colors(
                                focusedBorderColor = crt.accent,
                                unfocusedBorderColor = crt.border,
                                focusedTextColor = crt.accent,
                                unfocusedTextColor = crt.text,
                            ),
                        )
                        ExposedDropdownMenu(
                            expanded = expandedEffectDropdown,
                            onDismissRequest = { expandedEffectDropdown = false },
                            containerColor = crt.surface2,
                        ) {
                            WLED_EFFECT_NAMES.forEachIndexed { idx, name ->
                                DropdownMenuItem(
                                    text = {
                                        Text(
                                            text = "#$idx — $name",
                                            fontFamily = FontFamily.Monospace,
                                            fontSize = 12.sp,
                                            fontWeight = if (idx == effect) FontWeight.Bold else FontWeight.Normal,
                                            color = if (idx == effect) crt.accent else crt.text,
                                        )
                                    },
                                    onClick = {
                                        effect = idx
                                        expandedEffectDropdown = false
                                    },
                                )
                            }
                        }
                    }

                    Spacer(modifier = Modifier.height(10.dp))
                    Text(
                        text = if (value == 0) "BRIGHTNESS: 0 (POWER OFF)" else "BRIGHTNESS: $value / 255",
                        fontSize = 12.sp,
                        fontFamily = FontFamily.Monospace,
                        color = if (value == 0) crt.warning else crt.textSoft,
                    )
                    Slider(
                        value = value.coerceIn(0, 255).toFloat(),
                        onValueChange = { value = it.toInt() },
                        valueRange = 0f..255f,
                        colors = SliderDefaults.colors(thumbColor = crt.accent, activeTrackColor = crt.accent),
                    )
                    Text(text = "SPEED: $speed / 255", fontSize = 11.sp, fontFamily = FontFamily.Monospace, color = crt.muted)
                    Slider(value = speed.toFloat(), onValueChange = { speed = it.toInt() }, valueRange = 0f..255f)
                    Text(text = "INTENSITY: $intensity / 255", fontSize = 11.sp, fontFamily = FontFamily.Monospace, color = crt.muted)
                    Slider(value = intensity.toFloat(), onValueChange = { intensity = it.toInt() }, valueRange = 0f..255f)
                    Text(
                        text = if (numLeds == 0) "NUM LEDS: 0 (STRIP DEFAULT)" else "NUM LEDS: $numLeds",
                        fontSize = 11.sp,
                        fontFamily = FontFamily.Monospace,
                        color = crt.muted,
                    )
                    Slider(value = numLeds.coerceIn(0, 300).toFloat(), onValueChange = { numLeds = it.toInt() }, valueRange = 0f..300f)

                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.SpaceBetween,
                        modifier = Modifier.fillMaxWidth(),
                    ) {
                        val colorPreview = Color(android.graphics.Color.rgb(r, g, b))
                        Text(
                            text = "COLOR: ${String.format("#%02X%02X%02X", r, g, b)}",
                            fontSize = 12.sp,
                            fontFamily = FontFamily.Monospace,
                            color = crt.textSoft,
                        )
                        Box(
                            modifier = Modifier
                                .size(36.dp, 22.dp)
                                .background(colorPreview, RoundedCornerShape(6.dp))
                                .border(1.dp, crt.border, RoundedCornerShape(6.dp)),
                        )
                    }
                    Slider(value = r.toFloat(), onValueChange = { r = it.toInt() }, valueRange = 0f..255f, colors = SliderDefaults.colors(thumbColor = Color(0xFFFF5F6D), activeTrackColor = Color(0xFFFF5F6D)))
                    Slider(value = g.toFloat(), onValueChange = { g = it.toInt() }, valueRange = 0f..255f, colors = SliderDefaults.colors(thumbColor = Color(0xFF34F586), activeTrackColor = Color(0xFF34F586)))
                    Slider(value = b.toFloat(), onValueChange = { b = it.toInt() }, valueRange = 0f..255f, colors = SliderDefaults.colors(thumbColor = Color(0xFF38E0FF), activeTrackColor = Color(0xFF38E0FF)))

                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.SpaceBetween,
                        modifier = Modifier.fillMaxWidth(),
                    ) {
                        Text(text = "MUSIC SYNC (AUDIO REACTIVE)", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                        Switch(
                            checked = musicSync,
                            onCheckedChange = { musicSync = it },
                            colors = SwitchDefaults.colors(checkedThumbColor = crt.accent, checkedTrackColor = crt.accent.copy(alpha = 0.3f)),
                        )
                    }
                }
                "espnow" -> {
                    Text(text = "TARGET ESP-NOW NODE", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    Spacer(modifier = Modifier.height(4.dp))
                    ExposedDropdownMenuBox(
                        expanded = expandedNodeDropdown,
                        onExpandedChange = { next ->
                            if (next) focusManager.clearFocus()
                            expandedNodeDropdown = next
                        },
                        modifier = Modifier.fillMaxWidth(),
                    ) {
                        val nodeLabel = if (espnowNodeId == 0) {
                            "All Nodes (Broadcast)"
                        } else {
                            availableNodes.firstOrNull { it.id == espnowNodeId }?.let { "#${it.id} — ${it.name}" }
                                ?: "Node #$espnowNodeId"
                        }
                        OutlinedTextField(
                            value = nodeLabel,
                            onValueChange = {},
                            readOnly = true,
                            singleLine = true,
                            trailingIcon = { ExposedDropdownMenuDefaults.TrailingIcon(expanded = expandedNodeDropdown) },
                            supportingText = {
                                if (availableNodes.isEmpty()) {
                                    Text("Create named nodes in the 'Nodes' tab (or use Broadcast).", color = crt.muted)
                                }
                            },
                            modifier = Modifier
                                .menuAnchor(ExposedDropdownMenuAnchorType.PrimaryNotEditable)
                                .fillMaxWidth(),
                        )
                        ExposedDropdownMenu(
                            expanded = expandedNodeDropdown,
                            onDismissRequest = { expandedNodeDropdown = false },
                            containerColor = crt.surface2,
                        ) {
                            DropdownMenuItem(
                                text = { Text("All Nodes (Broadcast)", fontFamily = FontFamily.Monospace, color = if (espnowNodeId == 0) crt.accent else crt.text) },
                                onClick = { espnowNodeId = 0; expandedNodeDropdown = false },
                            )
                            availableNodes.forEach { nd ->
                                DropdownMenuItem(
                                    text = { Text("#${nd.id} — ${nd.name}", fontFamily = FontFamily.Monospace, color = if (espnowNodeId == nd.id) crt.accent else crt.text) },
                                    onClick = {
                                        espnowNodeId = nd.id
                                        pinText = (nd.channels.firstOrNull()?.pin ?: nd.defaultPin).toString()
                                        expandedNodeDropdown = false
                                    },
                                )
                            }
                        }
                    }
                    val selectedNode = availableNodes.firstOrNull { it.id == espnowNodeId }
                    if (selectedNode != null && selectedNode.channels.isNotEmpty()) {
                        Spacer(modifier = Modifier.height(8.dp))
                        Text(text = "NODE CHANNEL", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                        Spacer(modifier = Modifier.height(4.dp))
                        Row(
                            horizontalArrangement = Arrangement.spacedBy(8.dp),
                            modifier = Modifier
                                .fillMaxWidth()
                                .horizontalScroll(rememberScrollState()),
                        ) {
                            selectedNode.channels.forEachIndexed { idx, ch ->
                                val isSel = pin == ch.pin
                                FilterChip(
                                    selected = isSel,
                                    onClick = { pinText = ch.pin.toString() },
                                    label = {
                                        Text(
                                            text = "CH${idx + 1} ${ch.label.ifBlank { "Relay" }} (G${ch.pin})",
                                            fontFamily = FontFamily.Monospace,
                                            fontSize = 11.sp,
                                        )
                                    },
                                    colors = FilterChipDefaults.filterChipColors(
                                        selectedContainerColor = crt.accent.copy(alpha = 0.2f),
                                        selectedLabelColor = crt.accent,
                                    ),
                                )
                            }
                        }
                    }
                    Spacer(modifier = Modifier.height(8.dp))
                    Text(text = "REMOTE OPERATION", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    Spacer(modifier = Modifier.height(4.dp))
                    ExposedDropdownMenuBox(
                        expanded = expandedOpDropdown,
                        onExpandedChange = { next ->
                            if (next) focusManager.clearFocus()
                            expandedOpDropdown = next
                        },
                        modifier = Modifier.fillMaxWidth(),
                    ) {
                        val opLabel = ESPNOW_OPS.firstOrNull { it.first == espnowOp }?.second ?: "ON"
                        OutlinedTextField(
                            value = opLabel,
                            onValueChange = {},
                            readOnly = true,
                            singleLine = true,
                            trailingIcon = { ExposedDropdownMenuDefaults.TrailingIcon(expanded = expandedOpDropdown) },
                            modifier = Modifier
                                .menuAnchor(ExposedDropdownMenuAnchorType.PrimaryNotEditable)
                                .fillMaxWidth(),
                        )
                        ExposedDropdownMenu(
                            expanded = expandedOpDropdown,
                            onDismissRequest = { expandedOpDropdown = false },
                            containerColor = crt.surface2,
                        ) {
                            ESPNOW_OPS.forEach { (code, label) ->
                                DropdownMenuItem(
                                    text = {
                                        Text(
                                            text = label,
                                            fontFamily = FontFamily.Monospace,
                                            fontWeight = if (code == espnowOp) FontWeight.Bold else FontWeight.Normal,
                                            color = if (code == espnowOp) crt.accent else crt.text,
                                        )
                                    },
                                    onClick = {
                                        espnowOp = code
                                        expandedOpDropdown = false
                                    },
                                )
                            }
                        }
                    }
                    Spacer(modifier = Modifier.height(8.dp))
                    when (espnowOp) {
                        3 -> {
                            Text(text = "PULSE DURATION: ${durationMs}ms", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                            Slider(value = durationMs.toFloat(), onValueChange = { durationMs = it.toInt() }, valueRange = 20f..10000f)
                        }
                        4 -> {
                            Text(text = "REMOTE PWM DUTY: ${value.coerceIn(0, 100)}%", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                            Slider(value = value.coerceIn(0, 100).toFloat(), onValueChange = { value = it.toInt() }, valueRange = 0f..100f)
                        }
                        5 -> {
                            Text(text = "REMOTE SERVO ANGLE: $angle°", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                            Slider(value = angle.toFloat(), onValueChange = { angle = it.toInt() }, valueRange = 0f..180f)
                        }
                    }
                }
            }

            Spacer(modifier = Modifier.height(20.dp))

            // Action CTAs
            Row(
                horizontalArrangement = Arrangement.SpaceBetween,
                modifier = Modifier.fillMaxWidth(),
            ) {
                PhosphorButton(
                    text = "Test Action",
                    onClick = {
                        val currentAction = ActionConfig(
                            type = actionType,
                            pin = if (actionType == "log_only") 0 else pin,
                            value = value,
                            angle = angle,
                            freqHz = freqHz,
                            durationMs = durationMs,
                            r = r,
                            g = g,
                            b = b,
                            numLeds = if (actionType == "wled") numLeds.coerceIn(0, 300) else numLeds,
                            effect = effect,
                            speed = speed,
                            intensity = intensity,
                            musicSync = musicSync,
                            op = espnowOp,
                            nodeId = espnowNodeId,
                            mac = "",
                        )
                        onTest(currentAction)
                    },
                    modifier = Modifier.weight(1f),
                    enabled = !isPinInvalid && !isMacInvalid,
                )

                Spacer(modifier = Modifier.width(12.dp))

                PhosphorButton(
                    text = "Save Command",
                    onClick = {
                        val finalAction = ActionConfig(
                            type = actionType,
                            pin = if (actionType == "log_only") 0 else pin,
                            value = value,
                            angle = angle,
                            freqHz = freqHz,
                            durationMs = durationMs,
                            r = r,
                            g = g,
                            b = b,
                            numLeds = if (actionType == "wled") numLeds.coerceIn(0, 300) else numLeds,
                            effect = effect,
                            speed = speed,
                            intensity = intensity,
                            musicSync = musicSync,
                            op = espnowOp,
                            nodeId = espnowNodeId,
                            mac = "",
                        )
                        val updatedCmd = CommandItem(
                            id = command?.id ?: 0,
                            phrase = trimmedPhrase,
                            enabled = command?.enabled ?: true,
                            action = finalAction,
                        )
                        onSave(updatedCmd)
                        onDismiss()
                    },
                    isPrimary = true,
                    modifier = Modifier.weight(1f),
                    enabled = !isPinInvalid && !isMacInvalid && !isPhraseLengthInvalid && !isPhraseCharsInvalid && trimmedPhrase.isNotEmpty(),
                )
            }
            Spacer(modifier = Modifier.height(24.dp))
        }
    }
}
