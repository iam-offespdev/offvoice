package com.example.offvoice.ui.screens

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.ContentCopy
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Save
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.example.offvoice.data.model.ActionConfig
import com.example.offvoice.data.model.NodeConfig
import com.example.offvoice.ui.MainViewModel
import com.example.offvoice.ui.components.PhosphorButton
import com.example.offvoice.ui.components.PhosphorChip
import com.example.offvoice.ui.theme.LocalCrtColors

private fun generateNodeIno(node: NodeConfig, hubMac: String, channel: Int): String {
    val cleanMac = hubMac.ifBlank { "68:9D:D2:C3:48:C8" }
    val parts = cleanMac.split(":")
    val macBytes = if (parts.size == 6) {
        parts.joinToString(", ") { "0x${it.uppercase()}" }
    } else {
        "0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF"
    }
    val safeName = node.name.replace("\"", "")
    return """
/*
 * OffVoice Remote ESP-NOW Node — $safeName (ID: ${node.id})
 * Hub MAC: $cleanMac | Channel: $channel
 * Requires: ArduinoJson library (ESP32 / C3 / S3)
 */
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <ArduinoJson.h>

#define NODE_ID          ${node.id}
#define NODE_NAME        "$safeName"
#define DEFAULT_CHANNEL  $channel
#define DEFAULT_PIN      ${node.defaultPin}
#define RELAY_ACTIVE_LOW ${if (node.activeLow) 1 else 0}
#define HEARTBEAT_MS     10000

const uint8_t HUB_MAC[6] = { $macBytes };
struct PinSlot { int pin; bool used; bool state; unsigned long pulseOffAt; };
static PinSlot g_pins[16];
static unsigned long g_lastHb = 0;

static PinSlot* getSlot(int pin) {
  for (int i = 0; i < 16; i++) if (g_pins[i].used && g_pins[i].pin == pin) return &g_pins[i];
  for (int i = 0; i < 16; i++) if (!g_pins[i].used) {
    g_pins[i] = { pin, true, false, 0 };
    pinMode(pin, OUTPUT);
    digitalWrite(pin, RELAY_ACTIVE_LOW ? HIGH : LOW);
    return &g_pins[i];
  }
  return nullptr;
}
static void setPin(PinSlot* s, bool on) {
  s->state = on;
  digitalWrite(s->pin, on ? (RELAY_ACTIVE_LOW ? LOW : HIGH) : (RELAY_ACTIVE_LOW ? HIGH : LOW));
}
static void sendHeartbeat() {
  char msg[96];
  int n = snprintf(msg, sizeof(msg), "{\"v\":1,\"hb\":1,\"id\":%d,\"name\":\"%s\"}", NODE_ID, NODE_NAME);
  esp_now_send(HUB_MAC, (const uint8_t*)msg, n);
}
static void handleMsg(const char* json) {
  StaticJsonDocument<256> doc;
  if (deserializeJson(doc, json)) return;
  int id = doc["id"] | 0;
  if (id != 0 && id != NODE_ID) return;
  const char* op = doc["op"] | "on";
  int pin = doc["pin"] | DEFAULT_PIN;
  int val = doc["val"] | 0;
  int dur = doc["dur"] | 300;
  PinSlot* s = getSlot(pin); if (!s) return;
  if (!strcmp(op, "on")) { s->pulseOffAt = 0; setPin(s, true); }
  else if (!strcmp(op, "off")) { s->pulseOffAt = 0; setPin(s, false); }
  else if (!strcmp(op, "toggle")) { s->pulseOffAt = 0; setPin(s, !s->state); }
  else if (!strcmp(op, "pulse")) { setPin(s, true); s->pulseOffAt = millis() + constrain(dur, 20, 10000); }
  else if (!strcmp(op, "pwm")) { s->pulseOffAt = 0; analogWrite(pin, map(constrain(val, 0, 100), 0, 100, 0, 255)); }
  else if (!strcmp(op, "servo")) {
    int pu = map(constrain(val, 0, 180), 0, 180, 500, 2400);
    for (int i = 0; i < 15; i++) { digitalWrite(pin, HIGH); delayMicroseconds(pu); digitalWrite(pin, LOW); delayMicroseconds(20000 - pu); }
  }
  sendHeartbeat();
}
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
void onRecv(const esp_now_recv_info_t*, const uint8_t* d, int len) {
#else
void onRecv(const uint8_t*, const uint8_t* d, int len) {
#endif
  if (!d || len <= 0 || len >= 240) return;
  char buf[241]; memcpy(buf, d, len); buf[len] = '\0';
  handleMsg(buf);
}
void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA); WiFi.disconnect();
  esp_wifi_set_channel(DEFAULT_CHANNEL, WIFI_SECOND_CHAN_NONE);
  esp_now_init(); esp_now_register_recv_cb(onRecv);
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, HUB_MAC, 6);
  peer.channel = DEFAULT_CHANNEL; peer.encrypt = false;
  esp_now_add_peer(&peer);
  getSlot(DEFAULT_PIN); sendHeartbeat();
}
void loop() {
  unsigned long now = millis();
  if (now - g_lastHb >= HEARTBEAT_MS) { g_lastHb = now; sendHeartbeat(); }
  for (int i = 0; i < 16; i++) {
    if (g_pins[i].used && g_pins[i].pulseOffAt && (long)(now - g_pins[i].pulseOffAt) >= 0) {
      g_pins[i].pulseOffAt = 0; setPin(&g_pins[i], false);
    }
  }
  delay(10);
}
""".trimIndent()
}

@Composable
fun EspNowNodesScreen(
    viewModel: MainViewModel,
    modifier: Modifier = Modifier
) {
    val crt = LocalCrtColors.current
    val context = LocalContext.current
    val config by viewModel.editedConfig.collectAsState()
    val nodesResp by viewModel.nodesResponse.collectAsState()
    val isSaving by viewModel.isSaving.collectAsState()
    val hasUnsaved by viewModel.hasUnsavedChanges.collectAsState()

    var showCreateDialog by remember { mutableStateOf(false) }

    LaunchedEffect(Unit) {
        viewModel.refreshNodes()
    }

    val nodes = config?.nodes ?: emptyList()
    val liveById = remember(nodesResp) { nodesResp?.nodes?.associateBy { it.id } ?: emptyMap() }
    val hubMac = nodesResp?.hubMac.orEmpty()
    val channel = nodesResp?.channel ?: 1

    Box(modifier = modifier.fillMaxSize()) {
        LazyColumn(
            contentPadding = PaddingValues(16.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp),
            modifier = Modifier.fillMaxSize()
        ) {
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
                                text = "ESP-NOW NODES (${nodes.size}/16)",
                                fontSize = 13.sp,
                                fontFamily = FontFamily.Monospace,
                                fontWeight = FontWeight.Bold,
                                color = crt.accent
                            )
                            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                                PhosphorChip(text = "CH $channel", color = crt.accent)
                                IconButton(onClick = { viewModel.refreshNodes() }, modifier = Modifier.size(28.dp)) {
                                    Icon(Icons.Default.Refresh, contentDescription = "Refresh", tint = crt.textSoft)
                                }
                            }
                        }
                        Text(
                            text = "HUB MAC: ${hubMac.ifBlank { "Connect to load" }}",
                            fontSize = 11.sp,
                            fontFamily = FontFamily.Monospace,
                            color = crt.textSoft
                        )
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
                            PhosphorButton(
                                text = "+ Create Node",
                                icon = Icons.Default.Add,
                                onClick = { showCreateDialog = true },
                                isPrimary = true,
                                modifier = Modifier.weight(1f)
                            )
                            PhosphorButton(
                                text = when {
                                    isSaving -> "Saving..."
                                    hasUnsaved -> "Save*"
                                    else -> "Save Nodes"
                                },
                                icon = Icons.Default.Save,
                                onClick = { viewModel.saveConfig() },
                                enabled = !isSaving && config != null,
                                modifier = Modifier.weight(1f)
                            )
                        }
                    }
                }
            }

            if (nodes.isEmpty()) {
                item {
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .background(crt.surface, RoundedCornerShape(14.dp))
                            .border(1.dp, crt.border, RoundedCornerShape(14.dp))
                            .padding(24.dp),
                        contentAlignment = Alignment.Center
                    ) {
                        Text(
                            text = "No wireless nodes yet.\nTap '+ Create Node' to add Room 1, Room 2, etc.",
                            fontSize = 12.sp,
                            fontFamily = FontFamily.Monospace,
                            color = crt.muted
                        )
                    }
                }
            } else {
                items(nodes, key = { it.id }) { nd ->
                    val live = liveById[nd.id]
                    val online = live?.online == true
                    val statusText = when {
                        online -> "ONLINE · ${live!!.rssi} dBm · ${live.lastSeenS}s"
                        live != null && live.lastSeenS >= 0 -> "OFFLINE · ${live.lastSeenS}s"
                        else -> "WAITING HEARTBEAT"
                    }
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .background(crt.surface, RoundedCornerShape(14.dp))
                            .border(1.dp, if (online) crt.accent.copy(alpha = 0.55f) else crt.border, RoundedCornerShape(14.dp))
                            .padding(14.dp)
                    ) {
                        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                            Row(
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.SpaceBetween,
                                modifier = Modifier.fillMaxWidth()
                            ) {
                                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                    Box(
                                        modifier = Modifier
                                            .size(9.dp)
                                            .clip(CircleShape)
                                            .background(if (online) crt.accent else crt.muted)
                                    )
                                    PhosphorChip(text = "#${nd.id}", color = crt.accent)
                                    Text(
                                        text = nd.name,
                                        fontSize = 14.sp,
                                        fontWeight = FontWeight.Bold,
                                        color = crt.text
                                    )
                                }
                                Text(
                                    text = statusText,
                                    fontSize = 10.sp,
                                    fontFamily = FontFamily.Monospace,
                                    color = if (online) crt.accent else crt.muted
                                )
                            }

                            Text(
                                text = "MAC: ${nd.mac.ifBlank { live?.liveMac?.takeIf { it.isNotBlank() }?.let { "Auto ($it)" } ?: "Auto / Broadcast" }} · PIN ${nd.defaultPin} · ${if (nd.activeLow) "Active LOW" else "Active HIGH"}",
                                fontSize = 11.sp,
                                fontFamily = FontFamily.Monospace,
                                color = crt.textSoft
                            )

                            Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.fillMaxWidth()) {
                                PhosphorButton(
                                    text = "ON",
                                    onClick = { viewModel.testAction(ActionConfig(type = "espnow", nodeId = nd.id, mac = nd.mac, pin = nd.defaultPin, op = 1)) },
                                    isPrimary = true,
                                    modifier = Modifier.weight(1f)
                                )
                                PhosphorButton(
                                    text = "OFF",
                                    onClick = { viewModel.testAction(ActionConfig(type = "espnow", nodeId = nd.id, mac = nd.mac, pin = nd.defaultPin, op = 0)) },
                                    modifier = Modifier.weight(1f)
                                )
                                PhosphorButton(
                                    text = "Copy .ino",
                                    icon = Icons.Default.ContentCopy,
                                    onClick = {
                                        val code = generateNodeIno(nd, hubMac, channel)
                                        val cm = context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
                                        cm.setPrimaryClip(ClipData.newPlainText("${nd.name}.ino", code))
                                        viewModel.showMessage("Copied .ino sketch for ${nd.name}!")
                                    },
                                    modifier = Modifier.weight(1.4f)
                                )
                                IconButton(onClick = { viewModel.deleteNode(nd.id) }) {
                                    Icon(Icons.Default.Delete, contentDescription = "Delete", tint = crt.danger)
                                }
                            }
                        }
                    }
                }
            }

            val discovered = nodesResp?.discovered ?: emptyList()
            if (discovered.isNotEmpty()) {
                item {
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .background(crt.surface, RoundedCornerShape(14.dp))
                            .border(1.dp, crt.border, RoundedCornerShape(14.dp))
                            .padding(14.dp)
                    ) {
                        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                            Text(
                                text = "AUTO-DISCOVERED NODES",
                                fontSize = 12.sp,
                                fontFamily = FontFamily.Monospace,
                                fontWeight = FontWeight.Bold,
                                color = crt.warning
                            )
                            discovered.forEach { d ->
                                Row(
                                    verticalAlignment = Alignment.CenterVertically,
                                    horizontalArrangement = Arrangement.SpaceBetween,
                                    modifier = Modifier.fillMaxWidth()
                                ) {
                                    Column(modifier = Modifier.weight(1f)) {
                                        Text(d.name.ifBlank { "ESP Node" }, fontSize = 12.sp, fontWeight = FontWeight.SemiBold, color = crt.text)
                                        Text("${d.mac} · ${d.rssi} dBm", fontSize = 10.sp, fontFamily = FontFamily.Monospace, color = crt.muted)
                                    }
                                    PhosphorButton(
                                        text = "+ Add",
                                        onClick = {
                                            viewModel.addOrUpdateNode(
                                                NodeConfig(
                                                    id = 0,
                                                    name = d.name.ifBlank { "Room Node" },
                                                    mac = d.mac,
                                                    defaultPin = 2,
                                                    activeLow = false
                                                )
                                            )
                                        },
                                        isPrimary = true
                                    )
                                }
                            }
                        }
                    }
                }
            }

            item { Spacer(modifier = Modifier.height(24.dp)) }
        }
    }

    if (showCreateDialog) {
        var name by remember { mutableStateOf("Room ${nodes.size + 1}") }
        var mac by remember { mutableStateOf("") }
        var pinText by remember { mutableStateOf("2") }
        var activeLow by remember { mutableStateOf(false) }

        AlertDialog(
            onDismissRequest = { showCreateDialog = false },
            containerColor = crt.surface,
            title = { Text("CREATE ESP-NOW NODE", fontFamily = FontFamily.Monospace, fontWeight = FontWeight.Bold, color = crt.accent) },
            text = {
                Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    OutlinedTextField(value = name, onValueChange = { name = it.take(22) }, label = { Text("Node Name (e.g. Kitchen)") }, singleLine = true)
                    OutlinedTextField(value = mac, onValueChange = { mac = it.uppercase().take(17) }, label = { Text("MAC (blank = Auto/Broadcast)") }, singleLine = true)
                    OutlinedTextField(value = pinText, onValueChange = { if (it.isEmpty() || it.all(Char::isDigit)) pinText = it.take(2) }, label = { Text("Default GPIO / Relay Pin") }, singleLine = true)
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.SpaceBetween, modifier = Modifier.fillMaxWidth()) {
                        Text("Active-LOW Relay", color = crt.textSoft, fontSize = 13.sp)
                        Switch(checked = activeLow, onCheckedChange = { activeLow = it })
                    }
                }
            },
            confirmButton = {
                TextButton(onClick = {
                    viewModel.addOrUpdateNode(
                        NodeConfig(
                            id = 0,
                            name = name.trim().ifBlank { "Node ${nodes.size + 1}" },
                            mac = mac.trim(),
                            defaultPin = pinText.toIntOrNull()?.coerceIn(0, 48) ?: 2,
                            activeLow = activeLow
                        )
                    )
                    showCreateDialog = false
                }) {
                    Text("CREATE", fontFamily = FontFamily.Monospace, color = crt.accent)
                }
            },
            dismissButton = {
                TextButton(onClick = { showCreateDialog = false }) {
                    Text("CANCEL", fontFamily = FontFamily.Monospace, color = crt.muted)
                }
            }
        )
    }
}
