package com.example.offvoice.ui.components

import androidx.compose.animation.core.*
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.filled.Usb
import androidx.compose.material.icons.filled.Wifi
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.example.offvoice.R
import com.example.offvoice.data.model.ConnectionMode
import com.example.offvoice.data.model.CrtTheme
import com.example.offvoice.data.model.StatusResponse
import com.example.offvoice.ui.theme.LocalCrtColors

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun TopConnectionBar(
    mode: ConnectionMode,
    baseUrl: String,
    isConnected: Boolean,
    status: StatusResponse?,
    latencyMs: Long?,
    onOpenSheet: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val crt = LocalCrtColors.current

    val isListening = status?.listening == true
    val pulseAlphaState: State<Float> = if (isListening) {
        val infiniteTransition = rememberInfiniteTransition(label = "pulse")
        infiniteTransition.animateFloat(
            initialValue = 0.3f,
            targetValue = 1f,
            animationSpec = infiniteRepeatable(
                animation = tween(800, easing = LinearEasing),
                repeatMode = RepeatMode.Reverse
            ),
            label = "alpha"
        )
    } else {
        remember { mutableFloatStateOf(1f) }
    }
    val msLabel = latencyMs?.let { " · ${it}ms" }.orEmpty()
    val statusText = when {
        !isConnected -> "OFFLINE"
        isListening -> "LISTENING$msLabel"
        else -> "READY$msLabel"
    }

    val statusDotColor = when {
        !isConnected -> crt.danger
        latencyMs != null && latencyMs > 600L -> crt.danger
        latencyMs != null && latencyMs > 200L -> crt.warning
        else -> crt.accent
    }

    Surface(
        color = crt.surface,
        modifier = modifier
            .fillMaxWidth()
            .border(1.dp, crt.border)
    ) {
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween,
            modifier = Modifier
                .fillMaxWidth()
                .statusBarsPadding()
                .padding(horizontal = 14.dp, vertical = 8.dp)
        ) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                modifier = Modifier.weight(1f, fill = false)
            ) {
                Icon(
                    painter = painterResource(id = R.drawable.ic_offvoice_logo),
                    contentDescription = "OffVoice Logo",
                    tint = crt.accent,
                    modifier = Modifier.size(28.dp)
                )
                Spacer(modifier = Modifier.width(8.dp))
                Column {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Text(
                            text = "OFFVOICE",
                            fontSize = 15.sp,
                            fontFamily = FontFamily.Monospace,
                            fontWeight = FontWeight.Bold,
                            color = crt.accent,
                            maxLines = 1
                        )
                        Spacer(modifier = Modifier.width(6.dp))
                        PhosphorChip(
                            text = mode.name,
                            color = if (mode == ConnectionMode.WIFI) crt.accent else crt.warning
                        )
                    }
                    Text(
                        text = "Created by Abhishek",
                        fontSize = 9.sp,
                        fontFamily = FontFamily.Monospace,
                        color = crt.muted,
                        maxLines = 1,
                        softWrap = false,
                        overflow = TextOverflow.Ellipsis
                    )
                }
            }

            Spacer(modifier = Modifier.width(8.dp))

            Row(verticalAlignment = Alignment.CenterVertically) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    modifier = Modifier
                        .background(crt.console, RoundedCornerShape(20.dp))
                        .border(1.dp, crt.border, RoundedCornerShape(20.dp))
                        .padding(horizontal = 8.dp, vertical = 4.dp)
                ) {
                    Box(
                        modifier = Modifier
                            .size(7.dp)
                            .graphicsLayer { alpha = pulseAlphaState.value }
                            .background(statusDotColor, RoundedCornerShape(50))
                    )
                    Spacer(modifier = Modifier.width(5.dp))
                    Text(
                        text = statusText,
                        fontSize = 10.sp,
                        fontFamily = FontFamily.Monospace,
                        fontWeight = FontWeight.Bold,
                        color = statusDotColor,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                }

                Spacer(modifier = Modifier.width(8.dp))

                IconButton(
                    onClick = onOpenSheet,
                    modifier = Modifier.size(36.dp)
                ) {
                    Icon(
                        imageVector = Icons.Default.Settings,
                        contentDescription = "Connection Settings",
                        tint = crt.accent,
                        modifier = Modifier.size(20.dp)
                    )
                }
            }
        }
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun ConnectionSettingsSheet(
    mode: ConnectionMode,
    baseUrl: String,
    savedLanIps: Set<String>,
    crtTheme: CrtTheme,
    onModeChange: (ConnectionMode) -> Unit,
    onBaseUrlChange: (String) -> Unit,
    onThemeChange: (CrtTheme) -> Unit,
    onDismiss: () -> Unit
) {
    val crt = LocalCrtColors.current
    val sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)
    var inputUrl by remember(baseUrl) { mutableStateOf(baseUrl) }

    ModalBottomSheet(
        onDismissRequest = onDismiss,
        sheetState = sheetState,
        containerColor = crt.surface,
        contentColor = crt.text
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .navigationBarsPadding()
                .imePadding()
                .verticalScroll(rememberScrollState())
                .padding(horizontal = 20.dp, vertical = 10.dp)
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Icon(
                    painter = painterResource(id = R.drawable.ic_offvoice_logo),
                    contentDescription = "OffVoice Logo",
                    tint = crt.accent,
                    modifier = Modifier.size(24.dp)
                )
                Spacer(modifier = Modifier.width(8.dp))
                Text(
                    text = "TRANSPORT & DISPLAY SETTINGS",
                    fontSize = 15.sp,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold,
                    color = crt.accent
                )
            }

            Spacer(modifier = Modifier.height(16.dp))

            // Transport Mode Selection
            Text(text = "CONNECTION TRANSPORT", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
            Spacer(modifier = Modifier.height(6.dp))
            Row(modifier = Modifier.fillMaxWidth()) {
                PhosphorButton(
                    text = "Wi-Fi HTTP",
                    icon = Icons.Default.Wifi,
                    onClick = { onModeChange(ConnectionMode.WIFI) },
                    isPrimary = mode == ConnectionMode.WIFI,
                    modifier = Modifier.weight(1f)
                )
                Spacer(modifier = Modifier.width(10.dp))
                PhosphorButton(
                    text = "USB Serial",
                    icon = Icons.Default.Usb,
                    onClick = { onModeChange(ConnectionMode.USB) },
                    isPrimary = mode == ConnectionMode.USB,
                    modifier = Modifier.weight(1f)
                )
            }

            Spacer(modifier = Modifier.height(16.dp))

            // Wi-Fi HTTP Target Settings
            if (mode == ConnectionMode.WIFI) {
                Text(text = "DEVICE BASE URL / IP", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                Spacer(modifier = Modifier.height(6.dp))
                Row(verticalAlignment = Alignment.CenterVertically) {
                    OutlinedTextField(
                        value = inputUrl,
                        onValueChange = { inputUrl = it },
                        modifier = Modifier.weight(1f),
                        singleLine = true,
                        colors = OutlinedTextFieldDefaults.colors(
                            focusedBorderColor = crt.accent,
                            unfocusedBorderColor = crt.border
                        )
                    )
                    Spacer(modifier = Modifier.width(8.dp))
                    PhosphorButton(
                        text = "Set",
                        onClick = { onBaseUrlChange(inputUrl) },
                        isPrimary = true
                    )
                }

                Spacer(modifier = Modifier.height(8.dp))

                // Presets & Quick Hotspot Button
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(6.dp)
                ) {
                    PhosphorChip(
                        text = "HOTSPOT (192.168.4.1)",
                        color = crt.accent,
                        modifier = Modifier.clickable {
                            inputUrl = "http://192.168.4.1"
                            onBaseUrlChange("http://192.168.4.1")
                        }
                    )
                    savedLanIps.filterNot { it.contains("192.168.4.1") }.take(2).forEach { ip ->
                        PhosphorChip(
                            text = ip.removePrefix("http://"),
                            color = crt.textSoft,
                            modifier = Modifier.clickable {
                                inputUrl = ip
                                onBaseUrlChange(ip)
                            }
                        )
                    }
                }

                Spacer(modifier = Modifier.height(16.dp))
            }

            // CRT Theme Selection
            Text(text = "CRT PHOSPHOR THEME", fontSize = 12.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
            Spacer(modifier = Modifier.height(6.dp))
            Row(
                horizontalArrangement = Arrangement.spacedBy(10.dp),
                modifier = Modifier.fillMaxWidth()
            ) {
                CrtTheme.entries.forEach { theme ->
                    val themeLabel = when (theme) {
                        CrtTheme.GREEN -> "GRN"
                        CrtTheme.AMBER -> "AMB"
                        CrtTheme.ICE -> "ICE"
                        CrtTheme.LIGHT -> "WHT"
                    }
                    val themeAccent = when (theme) {
                        CrtTheme.GREEN -> Color(0xFF34F586)
                        CrtTheme.AMBER -> Color(0xFFFFAE24)
                        CrtTheme.ICE -> Color(0xFF38E0FF)
                        CrtTheme.LIGHT -> if (crtTheme == CrtTheme.LIGHT) Color(0xFF0F172A) else Color(0xFFF1F5F9)
                    }
                    Box(
                        modifier = Modifier
                            .weight(1f)
                            .background(
                                if (crtTheme == theme) themeAccent.copy(alpha = 0.2f) else crt.console,
                                RoundedCornerShape(10.dp)
                            )
                            .border(
                                1.dp,
                                if (crtTheme == theme) themeAccent else crt.border,
                                RoundedCornerShape(10.dp)
                            )
                            .clickable { onThemeChange(theme) }
                            .padding(vertical = 10.dp),
                        contentAlignment = Alignment.Center
                    ) {
                        Text(
                            text = themeLabel,
                            fontSize = 12.sp,
                            fontFamily = FontFamily.Monospace,
                            fontWeight = FontWeight.Bold,
                            color = themeAccent
                        )
                    }
                }
            }

            Spacer(modifier = Modifier.height(20.dp))

            // Developer Credit Footer
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(vertical = 8.dp),
                contentAlignment = Alignment.Center
            ) {
                Text(
                    text = "CREATED BY ABHISHEK",
                    fontSize = 11.sp,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold,
                    color = crt.accent.copy(alpha = 0.8f)
                )
            }

            Spacer(modifier = Modifier.height(20.dp))
        }
    }
}
