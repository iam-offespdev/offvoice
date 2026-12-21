package com.example.offvoice.ui.screens

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Clear
import androidx.compose.material.icons.filled.ContentCopy
import androidx.compose.material.icons.filled.Pause
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.example.offvoice.data.model.ConnectionMode
import com.example.offvoice.data.model.EventItem
import com.example.offvoice.ui.MainViewModel
import com.example.offvoice.ui.components.PhosphorButton
import com.example.offvoice.ui.components.PhosphorChip
import com.example.offvoice.ui.theme.LocalCrtColors

@Composable
fun LiveEventsScreen(
    viewModel: MainViewModel,
    modifier: Modifier = Modifier
) {
    val crt = LocalCrtColors.current
    val context = LocalContext.current

    val mode by viewModel.connectionMode.collectAsState()
    val events by viewModel.events.collectAsState()
    val rawLogs by viewModel.logs.collectAsState()

    var selectedFilter by remember { mutableStateOf("All") }
    var isAutoScrollPaused by remember { mutableStateOf(false) }

    val listState = rememberLazyListState()

    // Auto-scroll when new logs/events arrive
    LaunchedEffect(events.size, rawLogs.size) {
        if (!isAutoScrollPaused) {
            val totalItems = if (mode == ConnectionMode.USB) rawLogs.size else events.size
            if (totalItems > 0) {
                listState.animateScrollToItem(0)
            }
        }
    }

    val filteredEvents = remember(events, selectedFilter) {
        if (selectedFilter == "All") events else events.filter { it.kind.equals(selectedFilter, ignoreCase = true) }
    }

    Column(
        modifier = modifier
            .fillMaxSize()
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween,
            modifier = Modifier.fillMaxWidth()
        ) {
            Text(
                text = if (mode == ConnectionMode.USB) "LIVE SERIAL CONSOLE" else "LIVE EVENT FEED",
                fontSize = 15.sp,
                fontFamily = FontFamily.Monospace,
                fontWeight = FontWeight.Bold,
                color = crt.accent
            )

            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                PhosphorButton(
                    text = if (isAutoScrollPaused) "Resume" else "Pause",
                    icon = if (isAutoScrollPaused) Icons.Default.PlayArrow else Icons.Default.Pause,
                    onClick = { isAutoScrollPaused = !isAutoScrollPaused }
                )

                PhosphorButton(
                    text = "Clear",
                    icon = Icons.Default.Clear,
                    onClick = {
                        if (mode == ConnectionMode.USB) {
                            viewModel.clearLogs()
                            viewModel.clearEvents()
                        } else {
                            viewModel.clearEvents()
                        }
                    }
                )

                IconButton(
                    onClick = {
                        val textToCopy = if (mode == ConnectionMode.USB) {
                            rawLogs.joinToString("\n")
                        } else {
                            filteredEvents.joinToString("\n") { "[${it.kind.uppercase()}] ${it.text} (${(it.prob * 100).toInt()}%) +${formatUptime(it.tsMs)}" }
                        }
                        val clipboard = context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
                        clipboard.setPrimaryClip(ClipData.newPlainText("OffVoice Logs", textToCopy))
                        viewModel.showMessage("Copied to clipboard")
                    }
                ) {
                    Icon(imageVector = Icons.Default.ContentCopy, contentDescription = "Copy Logs", tint = crt.accent)
                }
            }
        }

        // Filter chips (for Wi-Fi Event Mode)
        if (mode == ConnectionMode.WIFI) {
            Row(
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                listOf("All", "command", "wake", "low_conf", "timeout").forEach { filter ->
                    val isSelected = selectedFilter.equals(filter, ignoreCase = true)
                    Box(
                        modifier = Modifier
                            .background(
                                if (isSelected) crt.accent.copy(alpha = 0.2f) else crt.console,
                                RoundedCornerShape(8.dp)
                            )
                            .border(
                                1.dp,
                                if (isSelected) crt.accent else crt.border,
                                RoundedCornerShape(8.dp)
                            )
                            .clickable { selectedFilter = filter }
                            .padding(horizontal = 10.dp, vertical = 6.dp)
                    ) {
                        Text(
                            text = filter.uppercase(),
                            fontSize = 10.sp,
                            fontFamily = FontFamily.Monospace,
                            fontWeight = FontWeight.Bold,
                            color = if (isSelected) crt.accent else crt.textSoft
                        )
                    }
                }
            }
        }

        // Event / Serial Log Feed Window
        Box(
            modifier = Modifier
                .weight(1f)
                .fillMaxWidth()
                .background(crt.console, RoundedCornerShape(12.dp))
                .border(1.dp, crt.border, RoundedCornerShape(12.dp))
                .padding(12.dp)
        ) {
            if (mode == ConnectionMode.USB) {
                // Raw Serial Console Feed
                if (rawLogs.isEmpty()) {
                    Text(
                        text = "Awaiting USB serial logs (115200 baud)...",
                        fontSize = 12.sp,
                        fontFamily = FontFamily.Monospace,
                        color = crt.muted,
                        modifier = Modifier.align(Alignment.Center)
                    )
                } else {
                    LazyColumn(
                        state = listState,
                        reverseLayout = true,
                        modifier = Modifier.fillMaxSize()
                    ) {
                        items(rawLogs.reversed()) { line ->
                            Text(
                                text = line,
                                fontSize = 11.sp,
                                fontFamily = FontFamily.Monospace,
                                color = if (line.startsWith("[JSON ERR]") || line.contains("E (")) crt.danger else crt.textSoft
                            )
                        }
                    }
                }
            } else {
                // Wi-Fi Events Feed
                if (filteredEvents.isEmpty()) {
                    Text(
                        text = "No events logged. Say 'Hi ESP' to wake the device!",
                        fontSize = 12.sp,
                        fontFamily = FontFamily.Monospace,
                        color = crt.muted,
                        modifier = Modifier.align(Alignment.Center)
                    )
                } else {
                    LazyColumn(
                        state = listState,
                        verticalArrangement = Arrangement.spacedBy(8.dp),
                        modifier = Modifier.fillMaxSize()
                    ) {
                        itemsIndexed(
                            items = filteredEvents,
                            key = { idx, it -> "${idx}_${it.tsMs}_${it.kind}_${it.cmdId}" }
                        ) { _, event ->
                            EventItemRow(event = event)
                        }
                    }
                }
            }
        }
    }
}

private fun formatUptime(tsMs: Long): String {
    val totalSec = (tsMs / 1000L).coerceAtLeast(0L)
    val hrs = totalSec / 3600L
    val mins = (totalSec % 3600L) / 60L
    val secs = totalSec % 60L
    return if (hrs > 0) {
        String.format("%d:%02d:%02d", hrs, mins, secs)
    } else {
        String.format("%02d:%02d", mins, secs)
    }
}

@Composable
fun EventItemRow(event: EventItem) {
    val crt = LocalCrtColors.current

    val kindColor = when (event.kind) {
        "command" -> crt.accent
        "wake" -> crt.warning
        "low_conf" -> crt.textSoft
        "timeout" -> crt.muted
        else -> crt.accent
    }

    val timeStr = remember(event.tsMs) { formatUptime(event.tsMs) }

    Row(
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.SpaceBetween,
        modifier = Modifier
            .fillMaxWidth()
            .background(crt.surface2, RoundedCornerShape(8.dp))
            .border(1.dp, crt.border, RoundedCornerShape(8.dp))
            .padding(10.dp)
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            PhosphorChip(text = event.kind.uppercase(), color = kindColor)
            Spacer(modifier = Modifier.width(8.dp))
            Text(
                text = event.text.ifEmpty { "Event trigger" },
                fontSize = 13.sp,
                fontWeight = FontWeight.SemiBold,
                color = crt.text
            )
        }

        Row(verticalAlignment = Alignment.CenterVertically) {
            if (event.prob > 0f) {
                Text(
                    text = "${(event.prob * 100).toInt()}%",
                    fontSize = 11.sp,
                    fontFamily = FontFamily.Monospace,
                    color = kindColor
                )
                Spacer(modifier = Modifier.width(8.dp))
            }
            Text(
                text = timeStr,
                fontSize = 10.sp,
                fontFamily = FontFamily.Monospace,
                color = crt.muted
            )
        }
    }
}
