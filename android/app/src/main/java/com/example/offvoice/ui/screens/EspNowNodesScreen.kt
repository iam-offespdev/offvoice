package com.example.offvoice.ui.screens

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.ContentCopy
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.Edit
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
import com.example.offvoice.data.model.FullDeviceConfig
import com.example.offvoice.data.model.NodeChannelConfig
import com.example.offvoice.data.model.NodeConfig
import com.example.offvoice.data.model.SceneConfig
import com.example.offvoice.data.model.SceneStepConfig
import kotlinx.serialization.encodeToString
import kotlinx.serialization.json.Json
import com.example.offvoice.ui.MainViewModel
import com.example.offvoice.ui.components.PhosphorButton
import com.example.offvoice.ui.components.PhosphorChip
import com.example.offvoice.ui.theme.LocalCrtColors

private const val MAX_NODE_CH = 8
private val DEFAULT_RELAY_PINS = listOf(4, 5, 16, 17, 18, 21, 22, 23)
private val DEFAULT_BTN_PINS = listOf(13, 14, 19, 25)
private val FALLBACK_PINS = listOf(2, 13, 14, 15, 19, 25, 38, 39)

private fun resizeChannels(chState: MutableList<NodeChannelConfig>, targetCount: Int) {
    val n = targetCount.coerceIn(1, MAX_NODE_CH)
    while (chState.size > n) chState.removeAt(chState.lastIndex)
    while (chState.size < n) {
        val used = chState.flatMap { listOf(it.pin, it.btnPin) }.toSet()
        val rp = DEFAULT_RELAY_PINS.firstOrNull { it !in used } ?: FALLBACK_PINS.firstOrNull { it !in used } ?: 2
        val bp = if (chState.size < 4) DEFAULT_BTN_PINS.firstOrNull { it !in used && it != rp } ?: -1 else -1
        chState.add(NodeChannelConfig(pin = rp, btnPin = bp, label = "Relay ${chState.size + 1}"))
    }
}

private fun findNodeConflicts(
    channels: List<NodeChannelConfig>,
    board: String = "esp32s3",
    masterBtnPin: Int = -1
): List<String> {
    val errors = mutableListOf<String>()
    val used = mutableMapOf<Int, String>()
    val maxPin = when (board) { "esp8266" -> 16; "esp32c3" -> 21; "esp32" -> 39; else -> 48 }
    fun isRes(p: Int) = when (board) { "esp32", "esp8266" -> p in 6..11; "esp32c3" -> p in 12..17; else -> p in 26..37 }
    channels.forEachIndexed { idx, ch ->
        val num = idx + 1
        when {
            ch.pin !in 0..maxPin -> errors.add("CH$num invalid relay GPIO ${ch.pin} for $board")
            isRes(ch.pin) -> errors.add("CH$num GPIO ${ch.pin} reserved on $board")
            board == "esp32" && ch.pin in 34..39 -> errors.add("CH$num GPIO ${ch.pin} input-only on ESP32")
            else -> {
                val prev = used.put(ch.pin, "CH$num Relay")
                if (prev != null) errors.add("Conflict: GPIO ${ch.pin} ($prev & CH$num Relay)")
            }
        }
        if (ch.btnPin != -1) {
            when {
                ch.btnPin !in 0..maxPin -> errors.add("CH$num invalid button GPIO ${ch.btnPin}")
                isRes(ch.btnPin) -> errors.add("CH$num button GPIO ${ch.btnPin} reserved on $board")
                else -> {
                    val prev = used.put(ch.btnPin, "CH$num Button")
                    if (prev != null) errors.add("Conflict: GPIO ${ch.btnPin} ($prev & CH$num Button)")
                }
            }
        }
    }
    if (masterBtnPin != -1) {
        if (masterBtnPin !in 0..maxPin || isRes(masterBtnPin)) {
            errors.add("Master Btn GPIO $masterBtnPin invalid/reserved on $board")
        } else {
            val prev = used.put(masterBtnPin, "Master Btn")
            if (prev != null) errors.add("Conflict: GPIO $masterBtnPin ($prev & Master Btn)")
        }
    }
    return errors
}

private fun generateNodeIno(node: NodeConfig, hubMac: String, channel: Int): String {
    val cleanMac = hubMac.ifBlank { "68:9D:D2:C3:48:C8" }
    val parts = cleanMac.split(":")
    val macBytes = if (parts.size == 6) {
        parts.joinToString(", ") { "0x${it.uppercase()}" }
    } else {
        "0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF"
    }
    val chs = node.channels.ifEmpty { listOf(NodeChannelConfig(pin = node.defaultPin, btnPin = -1, timerS = 0, label = "Light")) }
    val safeName = node.name.replace("\"", "")
    val rows = chs.joinToString(",\n") { c ->
        "  { ${c.pin}, ${c.btnPin}, ${c.timerS}UL, \"${c.label.replace("\"", "")}\", false, 0, 0, HIGH, HIGH, 0 }"
    }
    return """
/*
 * OffVoice Multi-Channel ESP-NOW Node — $safeName (ID: ${node.id}, Board: ${node.board})
 * Hub MAC: $cleanMac | Channel: $channel | Channels: ${chs.size}
 * Features: 2-Way ON/OFF Heartbeat, Power-Cut Recovery (mode=${node.bootMode}),
 *           Offline Auto-Off Timers, Push Buttons & Optional Master Button
 * Requires: ArduinoJson library
 */
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <ArduinoJson.h>
#include <Preferences.h>

#define NODE_ID          ${node.id}
#define NODE_NAME        "$safeName"
#define DEFAULT_CHANNEL  $channel
#define RELAY_ACTIVE_LOW ${if (node.activeLow) 1 else 0}
#define BOOT_MODE        ${node.bootMode}
#define MASTER_BTN_PIN   ${node.masterBtnPin}
#define HEARTBEAT_MS     10000
#define DEBOUNCE_MS      50

const uint8_t HUB_MAC[6] = { $macBytes };
Preferences g_prefs;
struct ChSlot { int pin; int btnPin; unsigned long timerS; const char* label; bool state; unsigned long pulseOffAt; unsigned long autoOffAt; int lastBtnRead; int stableBtn; unsigned long lastDebounceMs; };
static ChSlot g_ch[] = {
$rows
};
static const int CH_COUNT = sizeof(g_ch) / sizeof(g_ch[0]);
static unsigned long g_lastHb = 0, g_mDeb = 0, g_mDownAt = 0, g_mLastClick = 0;
static int g_mLast = HIGH, g_mStable = HIGH;
static bool g_mLongFired = false;

static uint32_t getStateMask() { uint32_t m = 0; for (int i = 0; i < CH_COUNT && i < 32; i++) if (g_ch[i].state) m |= (1UL << i); return m; }
static void saveStateMask() { if (BOOT_MODE == 2) g_prefs.putUInt("mask", getStateMask()); }
static void writeRelay(ChSlot& s, bool on, bool persist = true) {
  s.state = on;
  digitalWrite(s.pin, on ? (RELAY_ACTIVE_LOW ? LOW : HIGH) : (RELAY_ACTIVE_LOW ? HIGH : LOW));
  s.autoOffAt = (on && s.timerS > 0) ? millis() + s.timerS * 1000UL : 0;
  if (persist) saveStateMask();
}
static ChSlot* findByPin(int pin) { for (int i = 0; i < CH_COUNT; i++) if (g_ch[i].pin == pin) return &g_ch[i]; return nullptr; }
static void sendHeartbeat() {
  char msg[128];
  int n = snprintf(msg, sizeof(msg), "{\"v\":1,\"hb\":1,\"id\":%d,\"name\":\"%s\",\"st\":%lu}", NODE_ID, NODE_NAME, (unsigned long)getStateMask());
  esp_now_send(HUB_MAC, (const uint8_t*)msg, n);
}
static void allOff() { for (int i = 0; i < CH_COUNT; i++) { g_ch[i].pulseOffAt = 0; writeRelay(g_ch[i], false, false); } saveStateMask(); sendHeartbeat(); }
static void handleMsg(const char* json) {
  StaticJsonDocument<256> doc;
  if (deserializeJson(doc, json)) return;
  int id = doc["id"] | 0;
  if (id != 0 && id != NODE_ID) return;
  const char* op = doc["op"] | "on";
  int pin = doc["pin"] | g_ch[0].pin;
  int val = doc["val"] | 0;
  int dur = doc["dur"] | 300;
  ChSlot* s = findByPin(pin);
  if (!s) return;
  if (!strcmp(op, "on")) { s->pulseOffAt = 0; writeRelay(*s, true); }
  else if (!strcmp(op, "off")) { s->pulseOffAt = 0; writeRelay(*s, false); }
  else if (!strcmp(op, "toggle")) { s->pulseOffAt = 0; writeRelay(*s, !s->state); }
  else if (!strcmp(op, "pulse")) { writeRelay(*s, true, false); s->pulseOffAt = millis() + constrain(dur, 20, 10000); }
  else if (!strcmp(op, "pwm")) { s->pulseOffAt = 0; analogWrite(s->pin, map(constrain(val, 0, 100), 0, 100, 0, 255)); }
  else if (!strcmp(op, "servo")) {
    int pu = map(constrain(val, 0, 180), 0, 180, 500, 2400);
    for (int i = 0; i < 15; i++) { digitalWrite(s->pin, HIGH); delayMicroseconds(pu); digitalWrite(s->pin, LOW); delayMicroseconds(20000 - pu); }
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
  g_prefs.begin("offvoice", false);
  uint32_t savedMask = (BOOT_MODE == 2) ? g_prefs.getUInt("mask", 0) : 0;
  for (int i = 0; i < CH_COUNT; i++) {
    bool bootOn = (BOOT_MODE == 1) || (BOOT_MODE == 2 && (savedMask & (1UL << i)));
    digitalWrite(g_ch[i].pin, bootOn ? (RELAY_ACTIVE_LOW ? LOW : HIGH) : (RELAY_ACTIVE_LOW ? HIGH : LOW));
    pinMode(g_ch[i].pin, OUTPUT);
    g_ch[i].state = bootOn;
    if (bootOn && g_ch[i].timerS > 0) g_ch[i].autoOffAt = millis() + g_ch[i].timerS * 1000UL;
    if (g_ch[i].btnPin >= 0) pinMode(g_ch[i].btnPin, INPUT_PULLUP);
  }
  if (MASTER_BTN_PIN >= 0) pinMode(MASTER_BTN_PIN, INPUT_PULLUP);
  WiFi.mode(WIFI_STA); WiFi.disconnect();
  esp_wifi_set_channel(DEFAULT_CHANNEL, WIFI_SECOND_CHAN_NONE);
  esp_now_init(); esp_now_register_recv_cb(onRecv);
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, HUB_MAC, 6);
  peer.channel = DEFAULT_CHANNEL; peer.encrypt = false;
  esp_now_add_peer(&peer);
  sendHeartbeat();
}
void loop() {
  unsigned long now = millis();
  if (now - g_lastHb >= HEARTBEAT_MS) { g_lastHb = now; sendHeartbeat(); }
  if (MASTER_BTN_PIN >= 0) {
    int mr = digitalRead(MASTER_BTN_PIN);
    if (mr != g_mLast) { g_mDeb = now; g_mLast = mr; }
    if ((now - g_mDeb) > DEBOUNCE_MS && mr != g_mStable) {
      g_mStable = mr;
      if (mr == LOW) { g_mDownAt = now; g_mLongFired = false; }
      else if (!g_mLongFired) {
        if (g_mLastClick && (now - g_mLastClick) < 450) { g_mLastClick = 0; g_ch[0].pulseOffAt = 0; writeRelay(g_ch[0], !g_ch[0].state); sendHeartbeat(); }
        else g_mLastClick = now;
      }
    }
    if (g_mStable == LOW && !g_mLongFired && (now - g_mDownAt) >= 3000) { g_mLongFired = true; allOff(); }
  }
  for (int i = 0; i < CH_COUNT; i++) {
    if (g_ch[i].btnPin >= 0) {
      int r = digitalRead(g_ch[i].btnPin);
      if (r != g_ch[i].lastBtnRead) { g_ch[i].lastDebounceMs = now; g_ch[i].lastBtnRead = r; }
      if ((now - g_ch[i].lastDebounceMs) > DEBOUNCE_MS && r != g_ch[i].stableBtn) {
        g_ch[i].stableBtn = r;
        if (r == LOW) { g_ch[i].pulseOffAt = 0; writeRelay(g_ch[i], !g_ch[i].state); sendHeartbeat(); }
      }
    }
    if (g_ch[i].pulseOffAt && (long)(now - g_ch[i].pulseOffAt) >= 0) { g_ch[i].pulseOffAt = 0; writeRelay(g_ch[i], false, false); sendHeartbeat(); }
    if (g_ch[i].autoOffAt && (long)(now - g_ch[i].autoOffAt) >= 0) { g_ch[i].autoOffAt = 0; writeRelay(g_ch[i], false); sendHeartbeat(); }
  }
  delay(8);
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

    var editingNode by remember { mutableStateOf<NodeConfig?>(null) }
    var showNodeDialog by remember { mutableStateOf(false) }
    var showImportDialog by remember { mutableStateOf(false) }
    val jsonCodec = remember { Json { ignoreUnknownKeys = true; encodeDefaults = true; prettyPrint = true } }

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
                            Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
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
                                text = "Create Node",
                                icon = Icons.Default.Add,
                                onClick = {
                                    editingNode = null
                                    showNodeDialog = true
                                },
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
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
                            PhosphorButton(
                                text = "Export JSON",
                                onClick = {
                                    val c = config ?: return@PhosphorButton
                                    val str = jsonCodec.encodeToString(c)
                                    val cm = context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
                                    cm.setPrimaryClip(ClipData.newPlainText("offvoice-backup.json", str))
                                    viewModel.showMessage("Copied full JSON backup to clipboard!")
                                },
                                enabled = config != null,
                                modifier = Modifier.weight(1f)
                            )
                            PhosphorButton(
                                text = "Import JSON",
                                onClick = { showImportDialog = true },
                                enabled = config != null,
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
                            text = "No wireless room nodes yet.\nTap 'Create Node' to add multi-relay switchboards with push buttons!",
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
                    val chs = nd.channels.ifEmpty { listOf(NodeChannelConfig(pin = nd.defaultPin, btnPin = -1, label = "Relay 1")) }
                    val conflicts = findNodeConflicts(chs, nd.board, nd.masterBtnPin)
                    val statusText = when {
                        live != null && live.online -> "ONLINE · ${live.rssi} dBm · ${live.lastSeenS}s"
                        live != null && live.lastSeenS >= 0 -> "OFFLINE · ${live.lastSeenS}s"
                        else -> "WAITING HEARTBEAT"
                    }
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .background(crt.surface, RoundedCornerShape(14.dp))
                            .border(
                                1.dp,
                                when {
                                    conflicts.isNotEmpty() -> crt.danger
                                    online -> crt.accent.copy(alpha = 0.55f)
                                    else -> crt.border
                                },
                                RoundedCornerShape(14.dp)
                            )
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
                                    Text(text = nd.name, fontSize = 14.sp, fontWeight = FontWeight.Bold, color = crt.text)
                                }
                                Text(
                                    text = statusText,
                                    fontSize = 10.sp,
                                    fontFamily = FontFamily.Monospace,
                                    color = if (online) crt.accent else crt.muted
                                )
                            }

                            Text(
                                text = "MAC: ${nd.mac.ifBlank { live?.liveMac?.takeIf { it.isNotBlank() }?.let { "Auto ($it)" } ?: "Auto / Broadcast" }} · ${if (nd.activeLow) "Active LOW" else "Active HIGH"}",
                                fontSize = 11.sp,
                                fontFamily = FontFamily.Monospace,
                                color = crt.textSoft
                            )

                            // Per-channel Relay + Push Button Controls
                            chs.forEachIndexed { idx, ch ->
                                Row(
                                    verticalAlignment = Alignment.CenterVertically,
                                    horizontalArrangement = Arrangement.SpaceBetween,
                                    modifier = Modifier
                                        .fillMaxWidth()
                                        .background(crt.console, RoundedCornerShape(8.dp))
                                        .border(1.dp, crt.border, RoundedCornerShape(8.dp))
                                        .padding(horizontal = 10.dp, vertical = 6.dp)
                                ) {
                                    Column(modifier = Modifier.weight(1f)) {
                                        val isChOn = live != null && live.online && (live.stateMask and (1 shl idx)) != 0
                                        Text(
                                            text = "CH${idx + 1} · ${ch.label}${if (live != null && live.online) (if (isChOn) " [ON]" else " [OFF]") else ""}",
                                            fontSize = 12.sp,
                                            fontWeight = FontWeight.SemiBold,
                                            color = if (isChOn) crt.accent else crt.text
                                        )
                                        Text(
                                            text = "Relay G${ch.pin}${if (ch.btnPin >= 0) " · Btn G${ch.btnPin}" else " · No Btn"}${if (ch.timerS > 0) " · ${ch.timerS}s" else ""}",
                                            fontSize = 10.sp,
                                            fontFamily = FontFamily.Monospace,
                                            color = crt.muted
                                        )
                                    }
                                    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                                        PhosphorButton(
                                            text = "ON",
                                            onClick = { viewModel.testAction(ActionConfig(type = "espnow", nodeId = nd.id, mac = nd.mac, pin = ch.pin, op = 1)) },
                                            isPrimary = true
                                        )
                                        PhosphorButton(
                                            text = "OFF",
                                            onClick = { viewModel.testAction(ActionConfig(type = "espnow", nodeId = nd.id, mac = nd.mac, pin = ch.pin, op = 0)) }
                                        )
                                        PhosphorButton(
                                            text = "T",
                                            onClick = { viewModel.testAction(ActionConfig(type = "espnow", nodeId = nd.id, mac = nd.mac, pin = ch.pin, op = 2)) }
                                        )
                                    }
                                }
                            }

                            if (conflicts.isNotEmpty()) {
                                Column {
                                    conflicts.forEach { err ->
                                        Text(text = "• $err", fontSize = 11.sp, fontFamily = FontFamily.Monospace, color = crt.danger)
                                    }
                                }
                            }

                            Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.fillMaxWidth()) {
                                PhosphorButton(
                                    text = "Edit",
                                    icon = Icons.Default.Edit,
                                    onClick = {
                                        editingNode = nd
                                        showNodeDialog = true
                                    },
                                    modifier = Modifier.weight(1f)
                                )
                                PhosphorButton(
                                    text = "Copy .ino",
                                    icon = Icons.Default.ContentCopy,
                                    onClick = {
                                        val code = generateNodeIno(nd, hubMac, channel)
                                        val cm = context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
                                        cm.setPrimaryClip(ClipData.newPlainText("${nd.name}.ino", code))
                                        viewModel.showMessage("Copied ${chs.size}-CH .ino sketch for ${nd.name}!")
                                    },
                                    isPrimary = true,
                                    modifier = Modifier.weight(1.3f)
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
                                                NodeConfig(id = 0, name = d.name.ifBlank { "Room Node" }, mac = d.mac)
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

    if (showImportDialog) {
        var jsonText by remember { mutableStateOf("") }
        AlertDialog(
            onDismissRequest = { showImportDialog = false },
            containerColor = crt.surface,
            title = { Text("IMPORT BACKUP JSON", fontFamily = FontFamily.Monospace, fontWeight = FontWeight.Bold, color = crt.accent) },
            text = {
                OutlinedTextField(
                    value = jsonText,
                    onValueChange = { jsonText = it },
                    label = { Text("Paste OffVoice JSON backup") },
                    modifier = Modifier.fillMaxWidth().height(180.dp)
                )
            },
            confirmButton = {
                TextButton(onClick = {
                    runCatching {
                        val parsed = jsonCodec.decodeFromString<FullDeviceConfig>(jsonText.trim())
                        viewModel.updateConfig(parsed)
                        viewModel.showMessage("Backup imported! Tap Save* to write to ESP32.")
                        showImportDialog = false
                    }.onFailure {
                        viewModel.showMessage("Invalid JSON: ${it.message}")
                    }
                }) { Text("IMPORT", fontFamily = FontFamily.Monospace, color = crt.accent) }
            },
            dismissButton = {
                TextButton(onClick = { showImportDialog = false }) { Text("CANCEL", fontFamily = FontFamily.Monospace, color = crt.muted) }
            }
        )
    }

    if (showNodeDialog) {
        val base = editingNode
        var name by remember(base) { mutableStateOf(base?.name ?: "Room ${nodes.size + 1}") }
        var mac by remember(base) { mutableStateOf(base?.mac ?: "") }
        var activeLow by remember(base) { mutableStateOf(base?.activeLow ?: false) }
        var board by remember(base) { mutableStateOf(base?.board ?: "esp32s3") }
        var bootMode by remember(base) { mutableIntStateOf(base?.bootMode ?: 0) }
        var masterBtnText by remember(base) { mutableStateOf((base?.masterBtnPin ?: -1).toString()) }
        val masterBtnPin = masterBtnText.toIntOrNull() ?: -1
        val chState = remember(base) {
            mutableStateListOf<NodeChannelConfig>().apply {
                addAll(
                    base?.channels?.ifEmpty { listOf(NodeChannelConfig(pin = base.defaultPin, btnPin = -1, label = "Light")) }
                        ?: listOf(
                            NodeChannelConfig(pin = 4, btnPin = 13, label = "Light"),
                            NodeChannelConfig(pin = 5, btnPin = 14, label = "Fan")
                        )
                )
            }
        }
        val conflicts = findNodeConflicts(chState.toList(), board, masterBtnPin)

        AlertDialog(
            onDismissRequest = { showNodeDialog = false },
            containerColor = crt.surface,
            title = {
                Text(
                    text = if (base == null) "CREATE ROOM NODE" else "EDIT ROOM NODE #${base.id}",
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.Bold,
                    color = crt.accent
                )
            },
            text = {
                Column(
                    verticalArrangement = Arrangement.spacedBy(8.dp),
                    modifier = Modifier
                        .heightIn(max = 460.dp)
                        .verticalScroll(rememberScrollState())
                ) {
                    OutlinedTextField(value = name, onValueChange = { name = it.take(22) }, label = { Text("Room Name") }, singleLine = true)
                    OutlinedTextField(value = mac, onValueChange = { mac = it.uppercase().take(17) }, label = { Text("MAC (blank = Auto/Broadcast)") }, singleLine = true)
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.SpaceBetween, modifier = Modifier.fillMaxWidth()) {
                        Text("Active-LOW Relays", color = crt.textSoft, fontSize = 12.sp)
                        Switch(checked = activeLow, onCheckedChange = { activeLow = it })
                    }
                    Text("BOARD TYPE", fontSize = 11.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState())) {
                        listOf("esp32s3" to "ESP32-S3", "esp32" to "ESP32", "esp32c3" to "ESP32-C3", "esp8266" to "ESP8266").forEach { (id, lbl) ->
                            FilterChip(selected = board == id, onClick = { board = id }, label = { Text(lbl, fontSize = 11.sp, fontFamily = FontFamily.Monospace) })
                        }
                    }
                    Text("POWER-CUT RECOVERY", fontSize = 11.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState())) {
                        listOf(0 to "All OFF", 1 to "All ON", 2 to "Restore").forEach { (m, lbl) ->
                            FilterChip(selected = bootMode == m, onClick = { bootMode = m }, label = { Text(lbl, fontSize = 11.sp, fontFamily = FontFamily.Monospace) })
                        }
                    }
                    OutlinedTextField(
                        value = masterBtnText,
                        onValueChange = { if (it.isEmpty() || it == "-" || it.matches(Regex("^-?\\d{1,2}$"))) masterBtnText = it },
                        label = { Text("Master Btn (-1 off, dbl=CH1, 3s=ALL OFF)") },
                        singleLine = true
                    )
                    HorizontalDivider(color = crt.border)
                    Text("CHANNELS (SELECT 1–$MAX_NODE_CH)", fontSize = 11.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                    Row(
                        horizontalArrangement = Arrangement.spacedBy(6.dp),
                        modifier = Modifier
                            .fillMaxWidth()
                            .horizontalScroll(rememberScrollState())
                    ) {
                        for (count in 1..MAX_NODE_CH) {
                            FilterChip(
                                selected = chState.size == count,
                                onClick = { resizeChannels(chState, count) },
                                label = { Text("$count", fontFamily = FontFamily.Monospace, fontSize = 11.sp) },
                                colors = FilterChipDefaults.filterChipColors(
                                    selectedContainerColor = crt.accent.copy(alpha = 0.22f),
                                    selectedLabelColor = crt.accent,
                                )
                            )
                        }
                    }
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.SpaceBetween, modifier = Modifier.fillMaxWidth()) {
                        Text("RELAYS (${chState.size}/$MAX_NODE_CH)", fontSize = 11.sp, fontFamily = FontFamily.Monospace, color = crt.textSoft)
                        if (chState.size < MAX_NODE_CH) {
                            TextButton(onClick = { resizeChannels(chState, chState.size + 1) }) {
                                Text("+ ADD RELAY", fontSize = 11.sp, fontFamily = FontFamily.Monospace, color = crt.accent)
                            }
                        }
                    }
                    chState.forEachIndexed { idx, ch ->
                        Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                            OutlinedTextField(
                                value = ch.label,
                                onValueChange = { chState[idx] = ch.copy(label = it.take(14)) },
                                label = { Text("Label") },
                                singleLine = true,
                                modifier = Modifier.weight(1.3f)
                            )
                            OutlinedTextField(
                                value = ch.pin.toString(),
                                onValueChange = { v ->
                                    if (v.isEmpty() || v.all(Char::isDigit)) {
                                        chState[idx] = ch.copy(pin = v.toIntOrNull() ?: 0)
                                    }
                                },
                                label = { Text("Relay") },
                                singleLine = true,
                                modifier = Modifier.weight(0.8f)
                            )
                            OutlinedTextField(
                                value = ch.btnPin.toString(),
                                onValueChange = { v ->
                                    if (v.isEmpty() || v == "-" || v.matches(Regex("^-?\\d{1,2}$"))) {
                                        chState[idx] = ch.copy(btnPin = v.toIntOrNull() ?: -1)
                                    }
                                },
                                label = { Text("Btn") },
                                singleLine = true,
                                modifier = Modifier.weight(0.7f)
                            )
                            OutlinedTextField(
                                value = ch.timerS.toString(),
                                onValueChange = { v ->
                                    if (v.isEmpty() || v.all(Char::isDigit)) {
                                        chState[idx] = ch.copy(timerS = (v.toIntOrNull() ?: 0).coerceAtMost(86400))
                                    }
                                },
                                label = { Text("s") },
                                singleLine = true,
                                modifier = Modifier.weight(0.65f)
                            )
                            if (chState.size > 1) {
                                IconButton(onClick = { chState.removeAt(idx) }, modifier = Modifier.size(28.dp)) {
                                    Icon(Icons.Default.Delete, contentDescription = null, tint = crt.danger, modifier = Modifier.size(16.dp))
                                }
                            }
                        }
                    }
                    if (conflicts.isNotEmpty()) {
                        conflicts.forEach { err ->
                            Text(text = "• $err", fontSize = 10.sp, fontFamily = FontFamily.Monospace, color = crt.danger)
                        }
                    }
                }
            },
            confirmButton = {
                TextButton(
                    enabled = conflicts.isEmpty(),
                    onClick = {
                        val finalCh = chState.toList()
                        viewModel.addOrUpdateNode(
                            NodeConfig(
                                id = base?.id ?: 0,
                                name = name.trim().ifBlank { "Node ${nodes.size + 1}" },
                                mac = mac.trim(),
                                board = board,
                                defaultPin = finalCh.firstOrNull()?.pin ?: 4,
                                activeLow = activeLow,
                                bootMode = bootMode,
                                masterBtnPin = masterBtnPin,
                                channels = finalCh
                            )
                        )
                        showNodeDialog = false
                    }
                ) {
                    Text(if (base == null) "CREATE" else "UPDATE", fontFamily = FontFamily.Monospace, color = if (conflicts.isEmpty()) crt.accent else crt.muted)
                }
            },
            dismissButton = {
                TextButton(onClick = { showNodeDialog = false }) {
                    Text("CANCEL", fontFamily = FontFamily.Monospace, color = crt.muted)
                }
            }
        )
    }
}
