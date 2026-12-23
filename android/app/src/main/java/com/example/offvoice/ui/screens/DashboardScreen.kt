package com.example.offvoice.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Mic
import androidx.compose.material.icons.filled.Save
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.example.offvoice.data.model.CommandItem
import com.example.offvoice.ui.MainViewModel
import com.example.offvoice.ui.components.*
import com.example.offvoice.ui.theme.LocalCrtColors

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun DashboardScreen(
    viewModel: MainViewModel,
    onAddCommand: () -> Unit,
    onEditCommand: (CommandItem) -> Unit,
    modifier: Modifier = Modifier
) {
    val crt = LocalCrtColors.current
    val status by viewModel.status.collectAsState()
    val latencyMs by viewModel.lastLatencyMs.collectAsState()
    val isConnected by viewModel.isConnected.collectAsState()
    val config by viewModel.editedConfig.collectAsState()
    val validationRes by viewModel.validationResult.collectAsState()
    val isMicTestRunning by viewModel.isMicTestRunning.collectAsState()
    val micTestResult by viewModel.micTest.collectAsState()
    val isSaving by viewModel.isSaving.collectAsState()
    val hasUnsaved by viewModel.hasUnsavedChanges.collectAsState()

    var showMicTestDialog by remember { mutableStateOf(false) }
    var peakRms by remember { mutableFloatStateOf(0f) }
    var rmsTick by remember { mutableIntStateOf(0) }
    LaunchedEffect(status?.uptimeS, status?.micRms) {
        rmsTick++
    }

    val commands = config?.commands ?: emptyList()
    val reloadErrors = status?.reloadErrors ?: emptyList()

    Box(modifier = modifier.fillMaxSize()) {
        LazyColumn(
            contentPadding = PaddingValues(16.dp),
            verticalArrangement = Arrangement.spacedBy(16.dp),
            modifier = Modifier.fillMaxSize()
        ) {
            // Reload Errors Banner (if any)
            if (reloadErrors.isNotEmpty()) {
                item {
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .background(crt.danger.copy(alpha = 0.15f), RoundedCornerShape(10.dp))
                            .border(1.dp, crt.danger, RoundedCornerShape(10.dp))
                            .padding(12.dp)
                    ) {
                        Column {
                            Text(
                                text = "MULTINET G2P RELOAD ERRORS",
                                fontSize = 12.sp,
                                fontFamily = FontFamily.Monospace,
                                fontWeight = FontWeight.Bold,
                                color = crt.danger
                            )
                            Spacer(modifier = Modifier.height(4.dp))
                            reloadErrors.forEach { err ->
                                Text(
                                    text = "• $err",
                                    fontSize = 12.sp,
                                    color = crt.text
                                )
                            }
                        }
                    }
                }
            }

            // Compact Telemetry Grid
            item {
                Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
                        TelemetryCard(
                            label = "WAKENET",
                            value = status?.wakenet?.ifEmpty { "wn9_alexa" } ?: "wn9_alexa",
                            modifier = Modifier.weight(1f)
                        )
                        TelemetryCard(
                            label = "ACTIVE CMDS",
                            value = "${commands.count { it.enabled }} / ${commands.size}",
                            modifier = Modifier.weight(1f)
                        )
                    }
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
                        val probPct = ((status?.lastProb ?: 0f) * 100).toInt()
                        val lastMatchText = if (status?.lastCommand.isNullOrEmpty()) "None" else "${status?.lastCommand} ($probPct%)"
                        TelemetryCard(
                            label = "LAST MATCH",
                            value = lastMatchText,
                            modifier = Modifier.weight(1.3f),
                            highlight = status?.lastCommand?.isNotEmpty() == true
                        )
                        val freePsramMb = String.format("%.1f", (status?.freePsram ?: 0L) / 1024f / 1024f)
                        TelemetryCard(
                            label = "FREE PSRAM",
                            value = freePsramMb,
                            unit = "MB",
                            modifier = Modifier.weight(0.85f),
                        )
                        val currentLatency = latencyMs
                        val latencyValue = if (!isConnected || currentLatency == null) "--" else currentLatency.toString()
                        val latencyColor = when {
                            !isConnected || currentLatency == null -> crt.danger
                            currentLatency > 600L -> crt.danger
                            currentLatency > 200L -> crt.warning
                            else -> crt.accent
                        }
                        TelemetryCard(
                            label = "LATENCY",
                            value = latencyValue,
                            unit = if (currentLatency != null && isConnected) "ms" else null,
                            statusColor = latencyColor,
                            modifier = Modifier.weight(0.85f),
                        )
                    }
                }
            }

            // Live Signal Analyzer Card
            item {
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .background(crt.surface, RoundedCornerShape(14.dp))
                        .border(1.dp, crt.border, RoundedCornerShape(14.dp))
                        .padding(14.dp)
                ) {
                    Column {
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.SpaceBetween,
                            modifier = Modifier.fillMaxWidth()
                        ) {
                            Text(
                                text = "LIVE SIGNAL ANALYZER",
                                fontSize = 13.sp,
                                fontFamily = FontFamily.Monospace,
                                fontWeight = FontWeight.Bold,
                                color = crt.accent
                            )

                            PhosphorButton(
                                text = if (isMicTestRunning) "Testing..." else "Run Mic Test",
                                icon = Icons.Default.Mic,
                                onClick = {
                                    viewModel.runMicTest()
                                    showMicTestDialog = true
                                },
                                isPrimary = true,
                                enabled = !isMicTestRunning
                            )
                        }

                        Spacer(modifier = Modifier.height(10.dp))

                        SignalAnalyzerCanvas(
                            micRms = status?.micRms ?: 0f,
                            sampleTick = rmsTick,
                            onPeakChanged = { peakRms = it }
                        )

                        Spacer(modifier = Modifier.height(8.dp))

                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.SpaceBetween,
                            modifier = Modifier.fillMaxWidth()
                        ) {
                            Text(
                                text = "RMS: ${String.format("%.0f", status?.micRms ?: 0f)}  ·  PEAK: ${String.format("%.0f", peakRms)}",
                                fontSize = 11.sp,
                                fontFamily = FontFamily.Monospace,
                                color = crt.textSoft
                            )
                            Text(
                                text = "MULTINET7 + G2P",
                                fontSize = 10.sp,
                                fontFamily = FontFamily.Monospace,
                                color = crt.muted
                            )
                        }
                    }
                }
            }

            // Save & Apply Live Header Action
            item {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.SpaceBetween,
                    modifier = Modifier.fillMaxWidth()
                ) {
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        Text(
                            text = "COMMANDS (${commands.size}/80)",
                            fontSize = 13.sp,
                            fontFamily = FontFamily.Monospace,
                            fontWeight = FontWeight.Bold,
                            color = crt.text
                        )
                        if (hasUnsaved) {
                            PhosphorChip(text = "UNSAVED", color = crt.warning)
                        }
                    }

                    PhosphorButton(
                        text = if (isSaving) "Applying..." else "Save & Apply",
                        icon = Icons.Default.Save,
                        onClick = { viewModel.saveConfig() },
                        isPrimary = true,
                        enabled = !isSaving && validationRes.isValid && config != null
                    )
                }
            }

            // Commands List
            if (commands.isEmpty()) {
                item {
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(vertical = 32.dp),
                        contentAlignment = Alignment.Center
                    ) {
                        Text(
                            text = "No voice commands configured.\nTap '+ Add Command' below to create one.",
                            fontSize = 13.sp,
                            fontFamily = FontFamily.Monospace,
                            color = crt.muted
                        )
                    }
                }
            } else {
                itemsIndexed(commands, key = { _, item -> item.id }) { index, cmd ->
                    CommandCard(
                        index = index,
                        command = cmd,
                        nodes = config?.nodes ?: emptyList(),
                        onToggle = { viewModel.toggleCommand(cmd.id) },
                        onTest = { viewModel.testAction(cmd.action) },
                        onEdit = { onEditCommand(cmd) },
                        onDelete = { viewModel.deleteCommand(cmd.id) }
                    )
                }
            }

            // Developer Credit Footer
            item {
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(top = 16.dp, bottom = 40.dp),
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

        // FAB Add Command
        FloatingActionButton(
            onClick = onAddCommand,
            containerColor = crt.accent,
            contentColor = crt.bg,
            modifier = Modifier
                .align(Alignment.BottomEnd)
                .padding(20.dp)
        ) {
            Icon(imageVector = Icons.Default.Add, contentDescription = "Add Command")
        }
    }

    // Mic Test Result Dialog (wait for fresh result instead of showing stale verdict)
    if (showMicTestDialog) {
        val res = micTestResult
        AlertDialog(
            onDismissRequest = { if (!isMicTestRunning) showMicTestDialog = false },
            containerColor = crt.surface,
            title = {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(
                        text = if (isMicTestRunning || res == null) "TESTING MIC..." else "MIC VERDICT: ",
                        fontSize = 14.sp,
                        fontFamily = FontFamily.Monospace,
                        fontWeight = FontWeight.Bold,
                        color = crt.text
                    )
                    if (!isMicTestRunning && res != null) {
                        PhosphorChip(
                            text = res.verdict,
                            color = when (res.verdict) {
                                "OK" -> crt.accent
                                "TOO_QUIET" -> crt.warning
                                else -> crt.danger
                            }
                        )
                    }
                }
            },
            text = {
                if (isMicTestRunning) {
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(12.dp)
                    ) {
                        CircularProgressIndicator(
                            color = crt.accent,
                            strokeWidth = 2.dp,
                            modifier = Modifier.size(20.dp)
                        )
                        Text(
                            text = "Probing LEFT & RIGHT I2S slots...",
                            fontSize = 13.sp,
                            color = crt.textSoft
                        )
                    }
                } else if (res != null) {
                    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        Text(text = res.hint, fontSize = 13.sp, color = crt.textSoft)
                        HorizontalDivider(color = crt.border)
                        Text(
                            text = "LEFT CH (PRIMARY): RMS=${String.format("%.1f", res.left.rms)}, PCM=[${res.left.pcmMin}..${res.left.pcmMax}], Zero=${res.left.zeroPct}%",
                            fontSize = 11.sp,
                            fontFamily = FontFamily.Monospace,
                            color = crt.text
                        )
                        Text(
                            text = "RIGHT CH: RMS=${String.format("%.1f", res.right.rms)}, Zero=${res.right.zeroPct}%",
                            fontSize = 11.sp,
                            fontFamily = FontFamily.Monospace,
                            color = crt.muted
                        )
                    }
                } else {
                    Text(
                        text = "Mic test did not return a result. Check device connection and retry.",
                        fontSize = 13.sp,
                        color = crt.danger
                    )
                }
            },
            confirmButton = {
                TextButton(
                    onClick = { showMicTestDialog = false },
                    enabled = !isMicTestRunning
                ) {
                    Text("CLOSE", fontFamily = FontFamily.Monospace, color = crt.accent)
                }
            }
        )
    }
}
