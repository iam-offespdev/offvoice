package com.example.offvoice.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.Edit
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material3.*
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.example.offvoice.data.model.CommandItem
import com.example.offvoice.data.model.ESPNOW_OPS
import com.example.offvoice.data.model.NodeConfig
import com.example.offvoice.data.model.WLED_EFFECT_NAMES
import com.example.offvoice.ui.theme.LocalCrtColors

@Composable
fun CommandCard(
    index: Int,
    command: CommandItem,
    nodes: List<NodeConfig> = emptyList(),
    onToggle: () -> Unit,
    onTest: () -> Unit,
    onEdit: () -> Unit,
    onDelete: () -> Unit,
    modifier: Modifier = Modifier
) {
    val crt = LocalCrtColors.current
    val numStr = String.format("%02d", index + 1)
    val act = command.action

    Box(
        modifier = modifier
            .fillMaxWidth()
            .background(
                if (command.enabled) crt.surface else crt.console,
                RoundedCornerShape(12.dp)
            )
            .border(
                1.dp,
                if (command.enabled) crt.border else crt.muted.copy(alpha = 0.15f),
                RoundedCornerShape(12.dp)
            )
            .padding(12.dp)
    ) {
        Column {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween,
                modifier = Modifier.fillMaxWidth()
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(
                        text = numStr,
                        fontSize = 14.sp,
                        fontFamily = FontFamily.Monospace,
                        fontWeight = FontWeight.Bold,
                        color = crt.accent
                    )
                    Spacer(modifier = Modifier.width(8.dp))
                    Text(
                        text = command.phrase,
                        fontSize = 15.sp,
                        fontWeight = FontWeight.SemiBold,
                        color = if (command.enabled) crt.text else crt.muted
                    )
                }

                Switch(
                    checked = command.enabled,
                    onCheckedChange = { onToggle() },
                    colors = SwitchDefaults.colors(
                        checkedThumbColor = crt.accent,
                        checkedTrackColor = crt.accent.copy(alpha = 0.3f),
                        uncheckedThumbColor = crt.muted,
                        uncheckedTrackColor = crt.console
                    )
                )
            }

            Spacer(modifier = Modifier.height(8.dp))

            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(6.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                PhosphorChip(text = act.type.uppercase(), color = crt.accent)

                if (act.type != "log_only") {
                    PhosphorChip(
                        text = if (act.type == "wled" && act.pin < 0) "STRIP" else "PIN ${act.pin}",
                        color = crt.textSoft
                    )
                }

                when (act.type) {
                    "gpio_pulse" -> PhosphorChip(text = "${act.durationMs}ms", color = crt.muted)
                    "pwm" -> PhosphorChip(text = "VAL ${act.value}%", color = crt.textSoft)
                    "servo" -> PhosphorChip(text = "${act.angle}°", color = crt.textSoft)
                    "buzzer" -> PhosphorChip(text = "${act.freqHz}Hz / ${act.durationMs}ms", color = crt.textSoft)
                    "rgb" -> {
                        val hexColor = String.format("#%02X%02X%02X", act.r, act.g, act.b)
                        PhosphorChip(
                            text = "$hexColor (${act.numLeds} LED)",
                            color = Color(android.graphics.Color.rgb(act.r, act.g, act.b))
                        )
                    }
                    "wled" -> {
                        if (act.value == 0) {
                            PhosphorChip(text = "OFF", color = crt.danger)
                        } else {
                            val fxLabel = WLED_EFFECT_NAMES.getOrElse(act.effect) { "FX ${act.effect}" }
                                .removePrefix("Music: ")
                            PhosphorChip(
                                text = fxLabel.uppercase(),
                                color = Color(android.graphics.Color.rgb(act.r, act.g, act.b))
                            )
                            PhosphorChip(text = "BRI ${act.value}", color = crt.textSoft)
                            if (act.musicSync) {
                                PhosphorChip(text = "MUSIC", color = crt.warning)
                            }
                        }
                    }
                    "espnow" -> {
                        val opLabel = ESPNOW_OPS.firstOrNull { it.first == act.op }?.second ?: "ON"
                        val nodeName = if (act.nodeId > 0) {
                            nodes.firstOrNull { it.id == act.nodeId }?.name ?: "Node #${act.nodeId}"
                        } else if (act.mac.isNotBlank()) {
                            act.mac.takeLast(8)
                        } else {
                            "ALL NODES"
                        }
                        PhosphorChip(text = nodeName.uppercase(), color = crt.warning)
                        PhosphorChip(text = opLabel, color = crt.accent)
                    }
                }
            }

            Spacer(modifier = Modifier.height(10.dp))

            Row(
                horizontalArrangement = Arrangement.End,
                verticalAlignment = Alignment.CenterVertically,
                modifier = Modifier.fillMaxWidth()
            ) {
                PhosphorButton(
                    text = "Test",
                    icon = Icons.Default.PlayArrow,
                    onClick = onTest,
                    isPrimary = true,
                    enabled = command.enabled
                )
                Spacer(modifier = Modifier.width(8.dp))
                IconButton(onClick = onEdit) {
                    Icon(
                        imageVector = Icons.Default.Edit,
                        contentDescription = "Edit",
                        tint = crt.textSoft
                    )
                }
                IconButton(onClick = onDelete) {
                    Icon(
                        imageVector = Icons.Default.Delete,
                        contentDescription = "Delete",
                        tint = crt.danger
                    )
                }
            }
        }
    }
}
