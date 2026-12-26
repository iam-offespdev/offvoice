import { flashParts, fileToBinaryString } from "./flasher.js";
import { VoiceStudioSerial } from "./serial_client.js";

const $ = (id) => document.getElementById(id);
const FX_NAMES = [
  "Solid",
  "Blink",
  "Breathe",
  "Color Wipe",
  "Rainbow",
  "Rainbow Cycle",
  "Theater Chase",
  "Scanner",
  "Comet",
  "Fire 2012",
  "Sparkle",
  "Twinkle",
  "Color Waves",
  "Music: VU Meter",
  "Music: Bass Pulse",
  "Music: Freq Spectrum",
  "Music: Beat Strobe",
];
const ACTION_TYPES = [
  ["gpio_high", "GPIO HIGH"],
  ["gpio_low", "GPIO LOW"],
  ["gpio_toggle", "GPIO TOGGLE"],
  ["gpio_pulse", "GPIO PULSE"],
  ["pwm", "LED PWM (%)"],
  ["servo", "Servo Angle"],
  ["buzzer", "Buzzer Beep"],
  ["rgb", "WS2812 RGB"],
  ["wled", "WLED Effect"],
  ["espnow", "ESP-NOW Remote"],
  ["scene", "Scene / Macro"],
  ["log_only", "Log Only"],
];
const MAX_SCENES = 12;
const MAX_SCENE_STEPS = 6;
const BOARD_SAFE_RELAYS = {
  esp32s3: [4, 5, 16, 17, 18, 21, 22, 23],
  esp32: [4, 5, 16, 17, 18, 19, 21, 22],
  esp32c3: [2, 3, 4, 5, 6, 7, 8, 10],
  esp8266: [5, 4, 14, 12, 13, 16, 2, 15],
};
const BOARD_SAFE_BTNS = {
  esp32s3: [13, 14, 19, 25],
  esp32: [13, 14, 23, 25],
  esp32c3: [0, 1, 9, 20],
  esp8266: [12, 13, 14, 4],
};
const SCENE_OPS = [
  [0, "OFF"],
  [1, "ON"],
  [2, "TOGGLE"],
  [3, "PULSE"],
  [4, "PWM %"],
  [5, "SERVO °"],
  [6, "HUB WLED OFF"],
  [7, "HUB WLED ON"],
  [8, "HUB BEEP"],
];
const ESPNOW_OPS = [
  [0, "OFF"],
  [1, "ON"],
  [2, "TOGGLE"],
  [3, "PULSE"],
  [4, "PWM %"],
  [5, "SERVO °"],
];

let manifest = { builds: [] };
let selectedBuild = null;
let serialClient = null;
let usbCfg = null;
let statusTimer = null;
let usbConnected = false;
let serialBusy = false;
let usbLedState = {
  power: false,
  pin: 48,
  num_leds: 1,
  brightness: 140,
  effect: 5,
  speed: 128,
  intensity: 128,
  r: 0,
  g: 255,
  b: 136,
  music_sync: false,
  music_gain: 100,
};
const MAX_COMMANDS = 80;
const MAX_NODES = 16;
const MAX_NODE_CH = 8;

function resizeNodeChannels(nd, targetCount) {
  normalizeNode(nd);
  const relPool = BOARD_SAFE_RELAYS[nd.board] || BOARD_SAFE_RELAYS.esp32s3;
  const btnPool = BOARD_SAFE_BTNS[nd.board] || BOARD_SAFE_BTNS.esp32s3;
  const allowZero = nd.role === "sensor" || nd.role === "remote";
  const minCh = allowZero ? 0 : 1;
  const raw = Number(targetCount);
  const n = Math.max(minCh, Math.min(MAX_NODE_CH, Number.isNaN(raw) ? minCh : raw));
  if (nd.channels.length > n) {
    nd.channels.length = n;
  } else {
    while (nd.channels.length < n) {
      const used = new Set([...nd.channels.flatMap((c) => [Number(c.pin), Number(c.btn_pin)]), Number(nd.master_btn_pin ?? -1)]);
      const rPin = relPool.find((p) => !used.has(p)) ?? [2, 13, 14, 15, 19, 25, 38, 39].find((p) => !used.has(p)) ?? 2;
      const bPin = nd.channels.length < 4 ? (btnPool.find((p) => !used.has(p) && p !== rPin) ?? -1) : -1;
      nd.channels.push({ pin: rPin, btn_pin: bPin, timer_s: 0, label: `Relay ${nd.channels.length + 1}` });
    }
  }
  nd.default_pin = nd.channels[0]?.pin ?? 4;
}
let nodesStatus = { hub_mac: "", channel: 1, nodes: [], discovered: [] };
let nodesTimer = null;
const micSamples = new Array(72).fill(0);
let micPeak = 0;

function esc(str) {
  return String(str ?? "")
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;")
    .replace(/"/g, "&quot;");
}

const THEME_KEY = "vs_ui_theme_v2";
const VALID_THEMES = ["light", "white", "amber", "green"];

function getThemeColors() {
  const cs = getComputedStyle(document.documentElement);
  return {
    accent: cs.getPropertyValue("--accent").trim() || "#39ff88",
    danger: cs.getPropertyValue("--danger").trim() || "#ff5c6c",
    success: cs.getPropertyValue("--success").trim() || "#39ff88",
    warn: cs.getPropertyValue("--warn").trim() || "#ffbe3b",
    barIdle: cs.getPropertyValue("--bar-idle").trim() || "rgba(57,255,136,0.18)",
    barLow: cs.getPropertyValue("--bar-low").trim() || "#18b86a",
    barMid: cs.getPropertyValue("--bar-mid").trim() || "#39ff88",
    barHigh: cs.getPropertyValue("--bar-high").trim() || "#ffbe3b",
  };
}

function applyTheme(theme) {
  const t = VALID_THEMES.includes(theme) ? theme : "light";
  document.documentElement.setAttribute("data-theme", t);
  document.querySelectorAll("[data-theme-set]").forEach((b) => {
    b.classList.toggle("active", b.dataset.themeSet === t);
  });
  try { localStorage.setItem(THEME_KEY, t); } catch (_) {}
  renderMicBars();
}

function renderMicBars() {
  const canvas = $("micGraph");
  if (!canvas) return;
  const ctx = canvas.getContext("2d");
  const w = canvas.width;
  const h = canvas.height;
  const pal = getThemeColors();
  const latestRms = micSamples[micSamples.length - 1] || 0;

  if ($("micPeakLabel")) $("micPeakLabel").textContent = `Peak: ${Math.round(micPeak)}`;
  if ($("micLiveLabel")) $("micLiveLabel").textContent = `RMS: ${Math.round(latestRms)}`;

  ctx.clearRect(0, 0, w, h);

  // Dynamic scale (at least 600 so quiet noise doesn't look huge, grows for loud voice)
  const maxVal = Math.max(600, micPeak * 1.15, ...micSamples);
  const midY = h / 2;
  const gap = 4;
  const barW = Math.max(4, (w - gap * micSamples.length) / micSamples.length);

  // Clean mirrored phosphor bars (no horizontal grid/scanlines)
  for (let i = 0; i < micSamples.length; i++) {
    const v = micSamples[i];
    const norm = Math.min(1, v / maxVal);
    const barH = Math.max(3, norm * (h * 0.82));
    const x = i * (barW + gap) + 2;
    const y = midY - barH / 2;

    if (norm > 0.72) {
      ctx.fillStyle = pal.barHigh;
      ctx.shadowColor = pal.barHigh;
      ctx.shadowBlur = 10;
    } else if (norm > 0.35) {
      ctx.fillStyle = pal.barMid;
      ctx.shadowColor = pal.barMid;
      ctx.shadowBlur = 7;
    } else if (v > 10) {
      ctx.fillStyle = pal.barLow;
      ctx.shadowBlur = 0;
    } else {
      ctx.fillStyle = pal.barIdle;
      ctx.shadowBlur = 0;
    }

    ctx.beginPath();
    ctx.roundRect(x, y, barW, barH, 3);
    ctx.fill();
  }
  ctx.shadowBlur = 0;
}

function drawMicGraph(latestRms = 0) {
  micSamples.push(latestRms);
  if (micSamples.length > 72) micSamples.shift();
  if (latestRms > micPeak) micPeak = latestRms;
  else micPeak = Math.max(0, micPeak * 0.96);
  renderMicBars();
}

document.querySelectorAll("[data-theme-set]").forEach((btn) => {
  btn.addEventListener("click", () => applyTheme(btn.dataset.themeSet));
});
try {
  applyTheme(localStorage.getItem(THEME_KEY) || "light");
} catch (_) {
  applyTheme("light");
}

function toast(msg, ok = true) {
  const t = $("toast");
  const pal = getThemeColors();
  t.textContent = msg;
  t.style.borderColor = ok ? pal.accent : pal.danger;
  t.style.display = "block";
  clearTimeout(window._vsToast);
  window._vsToast = setTimeout(() => (t.style.display = "none"), 3400);
}

function appendLog(elId, line) {
  const el = $(elId);
  el.textContent += (el.textContent ? "\n" : "") + line;
  if (el.textContent.length > 12000) el.textContent = el.textContent.slice(-9000);
  el.scrollTop = el.scrollHeight;
}

// Tabs
document.querySelectorAll(".tab").forEach((btn) => {
  btn.addEventListener("click", () => {
    document.querySelectorAll(".tab").forEach((b) => b.classList.remove("active"));
    document.querySelectorAll(".panel").forEach((p) => p.classList.remove("active"));
    btn.classList.add("active");
    $("tab-" + btn.dataset.tab).classList.add("active");
    if (btn.dataset.title && $("wsTitle")) $("wsTitle").textContent = btn.dataset.title;
    if (btn.dataset.desc && $("wsDesc")) $("wsDesc").textContent = btn.dataset.desc;
    if (btn.dataset.tab === "nodes" && serialClient && usbConnected) {
      serialClient.send({ cmd: "get_nodes" }).catch(() => {});
      renderNodesView();
    }
  });
});

// Browser Web Serial badge
if ("serial" in navigator) {
  $("browserPill").textContent = "Web Serial: Ready";
  $("browserPill").classList.add("ok");
} else {
  $("browserPill").textContent = "Use Chrome/Edge for USB";
  $("browserPill").classList.add("warn");
}

// Load Firmware Manifest
async function loadManifest() {
  try {
    const res = await fetch("./firmware/manifest.json?t=" + Date.now(), { cache: "no-store" });
    if (!res.ok) throw new Error("manifest missing");
    manifest = await res.json();
  } catch (_) {
    manifest = {
      builds: [
        {
          id: "voicestudio-s3-hiesp",
          name: "OffVoice S3 (Alexa)",
          tag: "RECOMMENDED",
          description: "ESP32-S3 (16MB Flash / 8MB OPI PSRAM) • WakeNet9 'Alexa' + MultiNet7 English (up to 80 commands) • Built-in Wi-Fi UI + USB Serial Config.",
          chip: "ESP32-S3",
          version: "1.0.0",
          parts: [],
        },
      ],
    };
  }
  const grid = $("firmwareCards");
  grid.innerHTML = "";
  manifest.builds.forEach((b, idx) => {
    const card = document.createElement("div");
    card.className = "fw-card" + (idx === 0 ? " selected" : "");
    card.innerHTML = `
      <span class="fw-tag">${b.tag || b.chip || "ESP32-S3"}</span>
      <div class="fw-title">${b.name}</div>
      <div class="fw-desc">${b.description || ""}</div>
      <div class="fw-meta">Version ${b.version || "1.0.0"} &bull; ${b.chip || "ESP32-S3"} &bull; ${b.parts?.length ? b.parts.length + " image(s)" : "Build with export_firmware.sh"}</div>
    `;
    card.addEventListener("click", () => {
      document.querySelectorAll(".fw-card").forEach((c) => c.classList.remove("selected"));
      card.classList.add("selected");
      selectedBuild = b;
    });
    grid.appendChild(card);
    if (idx === 0) selectedBuild = b;
  });
}
loadManifest();

// Flash Selected Firmware
$("btnFlash").addEventListener("click", async () => {
  if (!selectedBuild || !selectedBuild.parts || !selectedBuild.parts.length) {
    toast("No firmware binaries found yet. Run scripts/export_firmware.sh or use 'Flash Custom .bin'.", false);
    return;
  }
  $("flashLog").textContent = "";
  $("btnFlash").disabled = true;
  try {
    await flashParts({
      parts: selectedBuild.parts.map((p) => ({
        url: "./firmware/" + p.path,
        offset: Number(p.offset),
        offsetHex: "0x" + Number(p.offset).toString(16),
        label: p.path,
      })),
      baudrate: Number($("baudSelect").value),
      eraseAll: $("eraseFlash").checked,
      onLog: (line) => appendLog("flashLog", line),
      onProgress: (stage, pct) => {
        $("flashStage").textContent = stage;
        $("flashPct").textContent = pct + "%";
        $("flashFill").style.width = pct + "%";
      },
    });
    toast("Firmware flashed successfully! Switch to Tab 2 to configure.");
  } catch (e) {
    appendLog("flashLog", "ERROR: " + e.message);
    toast(e.message, false);
  } finally {
    $("btnFlash").disabled = false;
  }
});

// Flash Custom Merged .bin at 0x0
$("btnUploadMerged").addEventListener("click", () => $("customBinInput").click());
$("customBinInput").addEventListener("change", async (e) => {
  const file = e.target.files?.[0];
  if (!file) return;
  $("flashLog").textContent = `Selected custom binary: ${file.name} (${Math.round(file.size / 1024)} KB)`;
  try {
    const dataStr = await fileToBinaryString(file);
    await flashParts({
      parts: [{ dataStr, offset: 0x0, offsetHex: "0x0", label: file.name }],
      baudrate: Number($("baudSelect").value),
      eraseAll: $("eraseFlash").checked,
      onLog: (line) => appendLog("flashLog", line),
      onProgress: (stage, pct) => {
        $("flashStage").textContent = stage;
        $("flashPct").textContent = pct + "%";
        $("flashFill").style.width = pct + "%";
      },
    });
    toast("Custom binary flashed!");
  } catch (err) {
    appendLog("flashLog", "ERROR: " + err.message);
    toast(err.message, false);
  } finally {
    e.target.value = "";
  }
});

// USB Serial Configurator
function setUsbUiConnected(connected) {
  usbConnected = connected;
  serialBusy = false;
  $("usbPill").textContent = connected ? "USB: Connected" : "USB: Disconnected";
  $("usbPill").classList.toggle("ok", connected);
  $("btnUsbConnect").classList.toggle("hidden", connected);
  $("btnUsbDisconnect").classList.toggle("hidden", !connected);
  ["btnUsbSave", "btnUsbMicTest", "btnUsbAddCmd", "btnUsbExport", "btnUsbImport", "btnUsbReload", "btnUsbReset", "btnUsbReboot", "btnUsbLedPower", "btnUsbLedApply", "btnSceneAdd", "btnSpkEnroll", "btnSpkSave", "btnSpkReset", "u_spk_mode", "u_spk_auto", "u_spk_lock"].forEach(
    (id) => ($(id).disabled = !connected)
  );
    if ($("btnNodeRefresh")) $("btnNodeRefresh").disabled = !connected;
    document.querySelectorAll("[data-fbtest]").forEach((b) => (b.disabled = !connected));
    if ($("btnNodeAdd")) $("btnNodeAdd").disabled = !connected;
    if ($("btnNodeSave")) $("btnNodeSave").disabled = !connected;
    if (!connected) {
      clearInterval(nodesTimer);
      nodesTimer = null;
      nodesStatus = { hub_mac: "", channel: 1, nodes: [], discovered: [] };
      renderNodesView();
      $("uErrBanner")?.classList.add("hidden");
      $("uRms").textContent = "0";
      $("uRmsFill").style.width = "0%";
      renderUsbCommands();
    } else {
      clearInterval(nodesTimer);
      nodesTimer = setInterval(() => {
        if (!serialBusy && serialClient && document.getElementById("tab-nodes")?.classList.contains("active")) {
          serialClient.send({ cmd: "get_nodes" }).catch(() => {});
        }
      }, 2500);
    }
}

function paramField(label, html) {
  return `<div class="param-field"><span>${label}</span>${html}</div>`;
}

function paramInputsHtml(i, a, dis) {
  const pin = paramField("GPIO", `<input type="number" min="0" max="48" value="${a.pin ?? 2}" title="GPIO pin" data-idx="${i}" data-k="pin" ${dis} />`);
  if (a.type === "log_only") return `<span class="muted">Logs event only</span>`;
  if (a.type === "pwm") {
    return `<div class="mini-params">${pin}${paramField("Duty %", `<input type="number" min="0" max="100" value="${a.value ?? 100}" title="Duty %" data-idx="${i}" data-k="value" ${dis} />`)}</div>`;
  }
  if (a.type === "servo") {
    return `<div class="mini-params">${pin}${paramField("Angle", `<input type="number" min="0" max="180" value="${a.angle ?? 90}" title="Angle (0-180)" data-idx="${i}" data-k="angle" ${dis} />`)}</div>`;
  }
  if (a.type === "gpio_pulse") {
    return `<div class="mini-params">${pin}${paramField("Pulse ms", `<input type="number" min="20" max="10000" value="${a.duration_ms ?? 300}" title="Duration ms" data-idx="${i}" data-k="duration_ms" ${dis} />`)}</div>`;
  }
  if (a.type === "buzzer") {
    return `<div class="mini-params">${pin}${paramField("Freq Hz", `<input type="number" min="100" max="10000" value="${a.freq_hz ?? 2000}" title="Hz" data-idx="${i}" data-k="freq_hz" ${dis} />`)}${paramField("Time ms", `<input type="number" min="20" max="5000" value="${a.duration_ms ?? 200}" title="ms" data-idx="${i}" data-k="duration_ms" ${dis} />`)}</div>`;
  }
  if (a.type === "rgb") {
    const hex = "#" + [a.r || 0, a.g || 0, a.b || 0].map((v) => Math.max(0, Math.min(255, Number(v) || 0)).toString(16).padStart(2, "0")).join("");
    return `<div class="mini-params">${pin}${paramField("Color", `<input type="color" value="${hex}" title="RGB Color" data-idx="${i}" data-k="color" ${dis} />`)}${paramField("LEDs", `<input type="number" min="1" max="300" value="${a.num_leds ?? 1}" title="LED count" data-idx="${i}" data-k="num_leds" ${dis} />`)}</div>`;
  }
  if (a.type === "wled") {
    const hex = "#" + [a.r || 0, a.g || 0, a.b || 0].map((v) => Math.max(0, Math.min(255, Number(v) || 0)).toString(16).padStart(2, "0")).join("");
    const opts = FX_NAMES.map((n, idx) => `<option value="${idx}" ${(a.effect ?? 0) === idx ? "selected" : ""}>${esc(n)}</option>`).join("");
    return `<div class="mini-params">${paramField("Effect", `<select data-idx="${i}" data-k="effect" ${dis}>${opts}</select>`)}${paramField("Bri", `<input type="number" min="0" max="255" value="${a.value ?? 160}" title="Brightness 0-255 (0=off)" data-idx="${i}" data-k="value" ${dis} />`)}${paramField("Color", `<input type="color" value="${hex}" title="Primary Color" data-idx="${i}" data-k="color" ${dis} />`)}${paramField("Sync", `<input type="checkbox" ${a.music_sync ? "checked" : ""} title="Music Sync" data-idx="${i}" data-k="music_sync" ${dis} />`)}</div>`;
  }
  if (a.type === "scene") {
    const scenes = usbCfg?.scenes || [];
    const sel = Number(a.value || 0);
    const sopts = scenes.length
      ? scenes.map((sc) => `<option value="${sc.id}" ${sel === sc.id ? "selected" : ""}>#${sc.id} ${esc(sc.name || "Scene")}</option>`).join("")
      : `<option value="0">No scenes (create in ESP-NOW Hub)</option>`;
    return `<div class="mini-params">${paramField("Scene", `<select data-idx="${i}" data-k="value" ${dis}>${sopts}</select>`)}</div>`;
  }
  if (a.type === "espnow") {
    const op = a.op ?? 1;
    const nodeId = a.node_id ?? 0;
    const nodes = usbCfg?.nodes || [];
    const selectedNode = nodes.find((nd) => nd.id === nodeId);
    const nodeOpts =
      `<option value="0" ${nodeId === 0 ? "selected" : ""}>All Nodes (Broadcast)</option>` +
      nodes
        .map((nd) => `<option value="${nd.id}" ${nodeId === nd.id ? "selected" : ""}>${esc(nd.name || "Node " + nd.id)}</option>`)
        .join("");
    const chs = selectedNode?.channels || [];
    const pinCtrl = chs.length
      ? paramField(
          "Channel",
          `<select data-idx="${i}" data-k="pin" ${dis}>${chs
            .map((ch, ci) => `<option value="${ch.pin}" ${Number(a.pin) === Number(ch.pin) ? "selected" : ""}>CH${ci + 1} ${esc(ch.label || "Relay")} (G${ch.pin})</option>`)
            .join("")}${chs.some((ch) => Number(ch.pin) === Number(a.pin)) ? "" : `<option value="${a.pin ?? chs[0].pin}" selected>Custom G${a.pin ?? chs[0].pin}</option>`}</select>`
        )
      : paramField("Pin", `<input type="number" min="0" max="48" value="${a.pin ?? 2}" data-idx="${i}" data-k="pin" ${dis} />`);
    const ops = ESPNOW_OPS.map(([k, n]) => `<option value="${k}" ${op === k ? "selected" : ""}>${n}</option>`).join("");
    const extra =
      op === 4
        ? paramField("Duty %", `<input type="number" min="0" max="100" value="${a.value ?? 100}" data-idx="${i}" data-k="value" ${dis} />`)
        : op === 5
        ? paramField("Angle", `<input type="number" min="0" max="180" value="${a.angle ?? 90}" data-idx="${i}" data-k="angle" ${dis} />`)
        : op === 3
        ? paramField("ms", `<input type="number" min="20" max="10000" value="${a.duration_ms ?? 300}" data-idx="${i}" data-k="duration_ms" ${dis} />`)
        : "";
    return `<div class="mini-params">${paramField("Node", `<select data-idx="${i}" data-k="node_id" ${dis}>${nodeOpts}</select>`)}${pinCtrl}${paramField("Op", `<select data-idx="${i}" data-k="op" ${dis}>${ops}</select>`)}${extra}</div>`;
  }
  return `<div class="mini-params">${pin}</div>`;
}

function renderUsbCommands() {
  const list = $("usbCmdList");
  if (!usbCfg || !usbConnected) {
    list.innerHTML = `<div class="empty-state">
      <svg width="26" height="26" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"><path d="M12 22v-5"/><path d="M9 8V2"/><path d="M15 8V2"/><path d="M18 8v5a4 4 0 0 1-4 4h-4a4 4 0 0 1-4-4V8Z"/></svg>
      <p>No active USB session. Click <b>Connect USB Device</b> above to load commands and live events.</p>
    </div>`;
    return;
  }
  list.innerHTML = "";
  const dis = usbConnected ? "" : "disabled";
  (usbCfg.commands || []).forEach((c, i) => {
    const row = document.createElement("div");
    row.className = "cmd-row" + (c.enabled ? "" : " cmd-disabled");
    const num = String(i + 1).padStart(2, "0");
    row.innerHTML = `
      <div class="cmd-num">${num}</div>
      <div><input value="${esc(c.phrase || "")}" placeholder="e.g. turn on blue" data-phrase="${i}" ${dis} /></div>
      <div><select data-type="${i}" ${dis}>${ACTION_TYPES.map(([k, v]) => `<option value="${k}" ${c.action.type === k ? "selected" : ""}>${v}</option>`).join("")}</select></div>
      <div>${paramInputsHtml(i, c.action, dis)}</div>
      <div class="cmd-row-actions">
        <button class="btn sm success" data-test="${i}" ${dis}>Test</button>
        <button class="btn sm ${c.enabled ? "is-on" : "is-off"}" data-toggle="${i}" ${dis}>${c.enabled ? "On" : "Off"}</button>
        <button class="btn sm danger" data-del="${i}" title="Delete command" ${dis}>&#x2715;</button>
      </div>
    `;
    list.appendChild(row);
  });

  list.querySelectorAll("[data-phrase]").forEach((el) =>
    el.addEventListener("input", () => (usbCfg.commands[+el.dataset.phrase].phrase = el.value))
  );
  list.querySelectorAll("[data-type]").forEach((el) =>
    el.addEventListener("change", () => {
      const idx = +el.dataset.type;
      usbCfg.commands[idx].action.type = el.value;
      if (el.value === "scene") {
        usbCfg.commands[idx].action.value = usbCfg?.scenes?.[0]?.id || 1;
      }
      renderUsbCommands();
    })
  );
  list.querySelectorAll("[data-k]").forEach((el) => {
    const sync = () => {
      const i = +el.dataset.idx;
      const k = el.dataset.k;
      if (k === "color") {
        usbCfg.commands[i].action.r = parseInt(el.value.slice(1, 3), 16) || 0;
        usbCfg.commands[i].action.g = parseInt(el.value.slice(3, 5), 16) || 0;
        usbCfg.commands[i].action.b = parseInt(el.value.slice(5, 7), 16) || 0;
      } else if (k === "music_sync") {
        usbCfg.commands[i].action.music_sync = !!el.checked;
      } else if (k === "mac") {
        usbCfg.commands[i].action.mac = el.value.trim();
      } else if (el.value !== "") {
        usbCfg.commands[i].action[k] = Number(el.value);
        if (k === "node_id") {
          const nd = (usbCfg.nodes || []).find((n) => n.id === Number(el.value));
          if (nd?.channels?.length) usbCfg.commands[i].action.pin = nd.channels[0].pin;
          renderUsbCommands();
        } else if (k === "op") {
          renderUsbCommands();
        }
      }
    };
    el.addEventListener("input", sync);
    el.addEventListener("change", sync);
  });
  list.querySelectorAll("[data-test]").forEach((el) =>
    el.addEventListener("click", () => {
      const act = usbCfg.commands[+el.dataset.test].action;
      serialClient?.send({ cmd: "test_action", action: act }).catch((e) => toast(e.message, false));
    })
  );
  list.querySelectorAll("[data-toggle]").forEach((el) =>
    el.addEventListener("click", () => {
      const i = +el.dataset.toggle;
      usbCfg.commands[i].enabled = !usbCfg.commands[i].enabled;
      renderUsbCommands();
    })
  );
  list.querySelectorAll("[data-del]").forEach((el) =>
    el.addEventListener("click", () => {
      usbCfg.commands.splice(+el.dataset.del, 1);
      renderUsbCommands();
    })
  );
}

function initLedEffectSelect() {
  const fxSel = $("u_l_fx");
  if (fxSel && !fxSel.options.length) {
    fxSel.innerHTML = FX_NAMES.map((n, idx) => `<option value="${idx}">${esc(n)}</option>`).join("");
  }
}
initLedEffectSelect();

function fillUsbLedForm(l) {
  if (!l) return;
  usbLedState = Object.assign({}, usbLedState, l);
  initLedEffectSelect();
  if ($("u_l_pin")) $("u_l_pin").value = l.pin ?? 48;
  if ($("u_l_num")) $("u_l_num").value = l.num_leds ?? 1;
  if ($("u_l_fx")) $("u_l_fx").value = l.effect ?? 5;
  if ($("u_l_bri")) $("u_l_bri").value = l.brightness ?? 140;
  if ($("u_l_spd")) $("u_l_spd").value = l.speed ?? 128;
  if ($("u_l_int")) $("u_l_int").value = l.intensity ?? 128;
  if ($("u_l_ms")) $("u_l_ms").value = String(!!l.music_sync);
  if ($("u_l_mg")) $("u_l_mg").value = l.music_gain ?? 100;
  if ($("u_l_col")) {
    $("u_l_col").value =
      "#" + [l.r || 0, l.g || 255, l.b || 136].map((x) => Math.max(0, Math.min(255, +x || 0)).toString(16).padStart(2, "0")).join("");
  }
  const pb = $("btnUsbLedPower");
  if (pb) {
    pb.textContent = "Power: " + (l.power ? "ON" : "OFF");
    pb.className = "btn btn-sm " + (l.power ? "success" : "danger");
  }
}

function applyUsbLed() {
  if (!serialClient || !usbConnected) return;
  const hex = $("u_l_col")?.value || "#00ff88";
  usbLedState.pin = +$("u_l_pin").value;
  usbLedState.num_leds = +$("u_l_num").value;
  usbLedState.effect = +$("u_l_fx").value;
  usbLedState.brightness = +$("u_l_bri").value;
  usbLedState.speed = +$("u_l_spd").value;
  usbLedState.intensity = +$("u_l_int").value;
  usbLedState.r = parseInt(hex.slice(1, 3), 16) || 0;
  usbLedState.g = parseInt(hex.slice(3, 5), 16) || 0;
  usbLedState.b = parseInt(hex.slice(5, 7), 16) || 0;
  usbLedState.music_sync = $("u_l_ms").value === "true";
  usbLedState.music_gain = +$("u_l_mg").value;
  serialClient.send({ cmd: "set_led", data: usbLedState }).catch((e) => toast(e.message, false));
}

function fillUsbForms(c) {
  $("u_dev").value = c.device_name || "";
  $("u_bclk").value = c.mic.bclk;
  $("u_ws").value = c.mic.ws;
  $("u_din").value = c.mic.din;
  $("u_gain").value = c.mic.gain_pct;
  $("u_timeout").value = c.sr.listen_timeout_ms;
  $("u_prob").value = c.sr.min_prob;
  $("u_cont").value = String(c.sr.continuous);
  if ($("u_wmode")) $("u_wmode").value = String(c.sr.wake_mode ?? 0);
  $("u_sled").value = c.sr.status_led_pin;
  $("u_stype").value = c.sr.status_led_type;
  if ($("u_bzpin")) $("u_bzpin").value = c.sr.buzzer_pin ?? -1;
  if ($("u_chime")) $("u_chime").value = String(!!c.sr.chime_enabled);
  const fb = c.fb || {};
  const setV = (id, v) => { if ($(id)) $(id).value = v; };
  setV("fb_rgb_en", String(fb.rgb_en ?? (c.sr.status_led_type === "ws2812")));
  setV("fb_rgb_pin", fb.rgb_pin ?? (c.sr.status_led_type === "ws2812" ? c.sr.status_led_pin : 48));
  setV("fb_gpio_en", String(fb.gpio_en ?? (c.sr.status_led_type === "gpio")));
  setV("fb_gpio_pin", fb.gpio_pin ?? (c.sr.status_led_type === "gpio" ? c.sr.status_led_pin : -1));
  setV("fb_pw", fb.pin_wake ?? -1);
  setV("fb_pl", fb.pin_listen ?? -1);
  setV("fb_po", fb.pin_ok ?? -1);
  setV("fb_night", String(!!fb.night_mode));
  setV("fb_cw", fb.wake_color || "#00e5ff");
  setV("fb_cl", fb.listen_color || "#0055ff");
  setV("fb_co", fb.ok_color || "#00ff66");
  setV("fb_ce", fb.err_color || "#ff2233");
  setV("fb_ct", fb.timeout_color || "#ff8800");
  setV("fb_bz_en", String(fb.buzzer_en ?? !!c.sr.chime_enabled));
  setV("fb_bz_pin", fb.buzzer_pin ?? c.sr.buzzer_pin ?? -1);
  setV("fb_whz", fb.wake_hz ?? 1950);
  setV("fb_ohz", fb.ok_hz ?? 2200);
  setV("fb_ehz", fb.err_hz ?? 620);
  setV("fb_thz", fb.timeout_hz ?? 900);
  if ($("fb_bw")) $("fb_bw").checked = fb.chime_wake ?? true;
  if ($("fb_bo")) $("fb_bo").checked = fb.chime_ok ?? true;
  if ($("fb_be")) $("fb_be").checked = fb.chime_err ?? true;
  if ($("fb_bt")) $("fb_bt").checked = !!fb.chime_timeout;
  $("u_ap_ssid").value = c.wifi.ap_ssid || "";
  $("u_ap_pass").value = c.wifi.ap_pass || "";
  $("u_sta_ssid").value = c.wifi.sta_ssid || "";
  $("u_sta_pass").value = c.wifi.sta_pass || "";
  if (c.led) fillUsbLedForm(Object.assign({}, c.led, { power: usbLedState.power }));
  renderUsbCommands();
}

function collectUsbForms() {
  usbCfg.device_name = $("u_dev").value.trim() || "OffVoice S3";
  usbCfg.mic = {
    bclk: +$("u_bclk").value,
    ws: +$("u_ws").value,
    din: +$("u_din").value,
    gain_pct: +$("u_gain").value,
  };
  usbCfg.sr = {
    listen_timeout_ms: +$("u_timeout").value,
    min_prob: +$("u_prob").value,
    continuous: $("u_cont").value === "true",
    wake_mode: +($("u_wmode")?.value ?? 0),
    status_led_pin: +$("u_sled").value,
    status_led_type: $("u_stype").value,
    buzzer_pin: $("fb_bz_pin") ? +$("fb_bz_pin").value : -1,
    chime_enabled: $("fb_bz_en") ? $("fb_bz_en").value === "true" : false,
  };
  usbCfg.fb = {
    rgb_en: $("fb_rgb_en")?.value === "true",
    rgb_pin: +($("fb_rgb_pin")?.value ?? 48),
    wake_color: $("fb_cw")?.value || "#00e5ff",
    listen_color: $("fb_cl")?.value || "#0055ff",
    ok_color: $("fb_co")?.value || "#00ff66",
    err_color: $("fb_ce")?.value || "#ff2233",
    timeout_color: $("fb_ct")?.value || "#ff8800",
    gpio_en: $("fb_gpio_en")?.value === "true",
    gpio_pin: +($("fb_gpio_pin")?.value ?? -1),
    pin_wake: +($("fb_pw")?.value ?? -1),
    pin_listen: +($("fb_pl")?.value ?? -1),
    pin_ok: +($("fb_po")?.value ?? -1),
    buzzer_en: $("fb_bz_en")?.value === "true",
    buzzer_pin: +($("fb_bz_pin")?.value ?? -1),
    chime_wake: !!$("fb_bw")?.checked,
    chime_ok: !!$("fb_bo")?.checked,
    chime_err: !!$("fb_be")?.checked,
    chime_timeout: !!$("fb_bt")?.checked,
    wake_hz: +($("fb_whz")?.value ?? 1950),
    ok_hz: +($("fb_ohz")?.value ?? 2200),
    err_hz: +($("fb_ehz")?.value ?? 620),
    timeout_hz: +($("fb_thz")?.value ?? 900),
    night_mode: $("fb_night")?.value === "true",
  };
  usbCfg.wifi = {
    ap_ssid: $("u_ap_ssid").value.trim(),
    ap_pass: $("u_ap_pass").value,
    sta_ssid: $("u_sta_ssid").value.trim(),
    sta_pass: $("u_sta_pass").value,
  };
  const hex = $("u_l_col")?.value || "#00ff88";
  usbCfg.led = {
    pin: +$("u_l_pin").value,
    num_leds: +$("u_l_num").value,
    brightness: +$("u_l_bri").value,
    effect: +$("u_l_fx").value,
    speed: +$("u_l_spd").value,
    intensity: +$("u_l_int").value,
    r: parseInt(hex.slice(1, 3), 16) || 0,
    g: parseInt(hex.slice(3, 5), 16) || 0,
    b: parseInt(hex.slice(5, 7), 16) || 0,
    music_sync: $("u_l_ms").value === "true",
    music_gain: +$("u_l_mg").value,
  };
}

function normalizeNode(nd) {
  if (!nd.board || !["esp32s3", "esp32", "esp32c3", "esp8266"].includes(nd.board)) nd.board = "esp32s3";
  if (!nd.role || !["relay", "sensor", "remote", "multi"].includes(nd.role)) nd.role = "relay";
  if (typeof nd.boot_mode !== "number") nd.boot_mode = 0;
  if (typeof nd.master_btn_pin !== "number") nd.master_btn_pin = -1;
  const allowZero = nd.role === "sensor" || nd.role === "remote";
  if (!Array.isArray(nd.channels)) nd.channels = [];
  if (!nd.channels.length && !allowZero) {
    nd.channels = [{ pin: nd.default_pin ?? 4, btn_pin: -1, timer_s: 0, label: "Light" }];
  }
  nd.channels.forEach((c) => {
    if (typeof c.timer_s !== "number") c.timer_s = 0;
  });
  nd.default_pin = nd.channels[0]?.pin ?? (nd.default_pin ?? 4);
  return nd;
}

function checkNodeConflicts(nd) {
  normalizeNode(nd);
  const errors = [];
  const warnings = [];
  const used = new Map();
  const chErr = new Set();
  const board = nd.board || "esp32s3";
  const maxPin = board === "esp8266" ? 16 : board === "esp32c3" ? 21 : board === "esp32" ? 39 : 48;
  const isRes = (p) =>
    (board === "esp32s3" && p >= 26 && p <= 37) ||
    ((board === "esp32" || board === "esp8266") && p >= 6 && p <= 11) ||
    (board === "esp32c3" && p >= 12 && p <= 17);
  (nd.channels || []).forEach((ch, idx) => {
    const p = Number(ch.pin);
    const bp = Number(ch.btn_pin);
    if (isNaN(p) || p < 0 || p > maxPin) {
      errors.push(`CH${idx + 1}: Invalid output GPIO ${ch.pin} for ${board}`);
      chErr.add(idx);
    } else if (isRes(p)) {
      errors.push(`CH${idx + 1}: GPIO ${p} reserved on ${board}`);
      chErr.add(idx);
    } else if (board === "esp32" && p >= 34 && p <= 39) {
      errors.push(`CH${idx + 1}: GPIO ${p} is input-only on classic ESP32`);
      chErr.add(idx);
    } else {
      if (used.has(p)) {
        errors.push(`Conflict: GPIO ${p} used by ${used.get(p)} and CH${idx + 1} Relay`);
        chErr.add(idx);
      } else used.set(p, `CH${idx + 1} Relay`);
    }
    if (bp !== -1 && !isNaN(bp)) {
      if (bp < 0 || bp > maxPin) {
        errors.push(`CH${idx + 1}: Invalid button GPIO ${ch.btn_pin} for ${board}`);
        chErr.add(idx);
      } else if (isRes(bp)) {
        errors.push(`CH${idx + 1}: Button GPIO ${bp} reserved on ${board}`);
        chErr.add(idx);
      } else {
        if (board === "esp32" && bp >= 34 && bp <= 39) warnings.push(`CH${idx + 1}: GPIO ${bp} needs external 10kΩ pull-up`);
        if (board === "esp8266" && bp === 16) warnings.push(`CH${idx + 1}: GPIO 16 (D0) needs external 10kΩ pull-up`);
        if (bp === 0) warnings.push(`CH${idx + 1}: GPIO 0 is BOOT strapping pin`);
        if (board === "esp8266" && (bp === 2 || bp === 15)) warnings.push(`CH${idx + 1}: GPIO ${bp} is a strapping pin on ESP8266`);
        if (used.has(bp)) {
          errors.push(`Conflict: GPIO ${bp} used by ${used.get(bp)} and CH${idx + 1} Button`);
          chErr.add(idx);
        } else used.set(bp, `CH${idx + 1} Button`);
      }
    }
  });
  const mb = Number(nd.master_btn_pin ?? -1);
  if (mb !== -1 && !isNaN(mb)) {
    if (mb < 0 || mb > maxPin || isRes(mb)) errors.push(`Master Btn GPIO ${mb} invalid/reserved on ${board}`);
    else if (used.has(mb)) errors.push(`Conflict: Master Btn GPIO ${mb} used by ${used.get(mb)}`);
  }
  return { errors, warnings, chErr };
}

function generateNodeIno(nd) {
  normalizeNode(nd);
  const hubMac = nodesStatus.hub_mac || "68:9D:D2:C3:48:C8";
  const ch = nodesStatus.channel || 1;
  const safeName = String(nd.name || `Node ${nd.id}`).replace(/"/g, "");
  const parts = /^([0-9A-Fa-f]{2}):([0-9A-Fa-f]{2}):([0-9A-Fa-f]{2}):([0-9A-Fa-f]{2}):([0-9A-Fa-f]{2}):([0-9A-Fa-f]{2})$/.exec(hubMac);
  const macBytes = parts ? parts.slice(1).map((x) => "0x" + x.toUpperCase()).join(", ") : "0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF";
  const chLines = nd.channels.length
    ? nd.channels
        .map((c) => `  { ${Number(c.pin)}, ${Number(c.btn_pin ?? -1)}, ${Number(c.timer_s ?? 0)}UL, "${String(c.label || "Relay").replace(/"/g, "")}", false, 0, 0, HIGH, HIGH, 0 }`)
        .join(",\n")
    : `  { -1, -1, 0UL, "none", false, 0, 0, HIGH, HIGH, 0 }`;
  if (nd.role === "sensor" && nd.channels.length === 0) {
    const is8266 = nd.board === "esp8266";
    const pirPin = is8266 ? 5 : nd.board === "esp32c3" ? 4 : 13;
    return `/*
 * OffVoice ESP-NOW Sensor Node — ${safeName} (ID: ${nd.id}, Board: ${nd.board.toUpperCase()})
 * Hub MAC (ref): ${hubMac} | Channel: ${ch}
 * Sends broadcast telemetry JSON: {"v":1,"hb":1,"id":${nd.id},"name":"${safeName}","temp":28.4,"hum":61,"pir":0,"bat":100}
 * Wire PIR OUT -> GPIO ${pirPin} (change below as needed). Uncomment DHT/BME280 reads for real temp/hum.
 */
#include <Arduino.h>
${is8266 ? "#include <ESP8266WiFi.h>\n#include <espnow.h>" : "#include <WiFi.h>\n#include <esp_now.h>\n#include <esp_wifi.h>"}

#define NODE_ID         ${nd.id}
#define NODE_NAME       "${safeName}"
#define DEFAULT_CHANNEL ${ch}
#define PIR_PIN         ${pirPin}
#define REPORT_MS       5000

${is8266 ? "uint8_t" : "const uint8_t"} BCAST_MAC[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
unsigned long g_lastTx = 0;
int g_lastPir = -1;

void sendTelemetry(int pir) {
  float temp = 0.0f; // replace with DHT/BME280 reading
  float hum  = 0.0f; // replace with DHT/BME280 reading
  char msg[160];
  int n = snprintf(msg, sizeof(msg),
    "{\\"v\\":1,\\"hb\\":1,\\"id\\":%d,\\"name\\":\\"%s\\",\\"pir\\":%d,\\"temp\\":%.1f,\\"hum\\":%.1f,\\"bat\\":100}",
    NODE_ID, NODE_NAME, pir, temp, hum);
  esp_now_send(BCAST_MAC, (${is8266 ? "uint8_t*" : "const uint8_t*"})msg, n);
  Serial.printf("[SENSOR TX] %s\\n", msg);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIR_PIN, INPUT);
  WiFi.mode(WIFI_STA); WiFi.disconnect();
  ${is8266 ? "wifi_set_channel(DEFAULT_CHANNEL);\n  if (esp_now_init() != 0) { Serial.println(\"esp_now_init failed\"); return; }\n  esp_now_set_self_role(ESP_NOW_ROLE_CONTROLLER);\n  esp_now_add_peer(BCAST_MAC, ESP_NOW_ROLE_SLAVE, DEFAULT_CHANNEL, NULL, 0);" : "esp_wifi_set_channel(DEFAULT_CHANNEL, WIFI_SECOND_CHAN_NONE);\n  // esp_wifi_set_max_tx_power(34); // enable on ESP32-C3 SuperMini if TX fails\n  if (esp_now_init() != ESP_OK) { Serial.println(\"esp_now_init failed\"); return; }\n  esp_now_peer_info_t p = {};\n  memcpy(p.peer_addr, BCAST_MAC, 6); p.channel = DEFAULT_CHANNEL; p.encrypt = false;\n  esp_now_add_peer(&p);"}
  Serial.printf("\\n=== OffVoice Sensor Node: %s (ID=%d, CH=%d) ===\\nMAC: %s\\n", NODE_NAME, NODE_ID, DEFAULT_CHANNEL, WiFi.macAddress().c_str());
  sendTelemetry(digitalRead(PIR_PIN));
}

void loop() {
  int pir = digitalRead(PIR_PIN);
  unsigned long now = millis();
  if (pir != g_lastPir || now - g_lastTx >= REPORT_MS) {
    g_lastPir = pir;
    g_lastTx = now;
    sendTelemetry(pir);
  }
  delay(100);
}
`;
  }
  if (nd.board === "esp8266") {
    return `/*
 * OffVoice Multi-Channel ESP-NOW Node — ${safeName} (ID: ${nd.id}, Board: ESP8266)
 * Hub MAC (ref): ${hubMac} | Channel: ${ch} | Channels: ${nd.channels.length}
 * Features: 2-Way Broadcast Heartbeat, Auto-Off Timers, Push Buttons & Optional Master Button
 * Requires: ArduinoJson library (ESP8266 Arduino core)
 */
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <espnow.h>
#include <ArduinoJson.h>

#define NODE_ID          ${nd.id}
#define NODE_NAME        "${safeName}"
#define DEFAULT_CHANNEL  ${ch}
#define RELAY_ACTIVE_LOW ${nd.active_low ? 1 : 0}
#define MASTER_BTN_PIN   ${nd.master_btn_pin ?? -1}
#define HEARTBEAT_MS     10000
#define DEBOUNCE_MS      50

uint8_t BCAST_MAC[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
uint8_t HUB_MAC[6]   = { ${macBytes} }; // reference only

struct ChSlot {
  int pin;
  int btnPin;
  unsigned long timerS;
  const char* label;
  bool state;
  unsigned long pulseOffAt;
  unsigned long autoOffAt;
  int lastBtnRead;
  int stableBtn;
  unsigned long lastDebounceMs;
};

static ChSlot g_ch[] = {
${chLines}
};
static const int CH_COUNT = ${nd.channels.length};
static unsigned long g_lastHb = 0;

static uint32_t getStateMask() {
  uint32_t m = 0;
  for (int i = 0; i < CH_COUNT && i < 32; i++) if (g_ch[i].state) m |= (1UL << i);
  return m;
}
static void writeRelay(ChSlot& s, bool on) {
  s.state = on;
  digitalWrite(s.pin, on ? (RELAY_ACTIVE_LOW ? LOW : HIGH) : (RELAY_ACTIVE_LOW ? HIGH : LOW));
  if (on && s.timerS > 0) s.autoOffAt = millis() + (s.timerS * 1000UL);
  else if (!on) s.autoOffAt = 0;
}
static ChSlot* findByPin(int pin) {
  for (int i = 0; i < CH_COUNT; i++) if (g_ch[i].pin == pin) return &g_ch[i];
  return nullptr;
}
static void sendHeartbeat() {
  char msg[128];
  int n = snprintf(msg, sizeof(msg), "{\\"v\\":1,\\"hb\\":1,\\"id\\":%d,\\"name\\":\\"%s\\",\\"st\\":%lu}", NODE_ID, NODE_NAME, (unsigned long)getStateMask());
  esp_now_send(BCAST_MAC, (uint8_t*)msg, n);
}
static void handleMsg(const char* json) {
  StaticJsonDocument<256> doc;
  if (deserializeJson(doc, json)) return;
  int id = doc["id"] | 0;
  if (id != 0 && id != NODE_ID) return;
  const char* op = doc["op"] | "";
  if (!op[0]) return;
  if (CH_COUNT == 0) return;
  int pin = doc["pin"] | g_ch[0].pin;
  int val = doc["val"] | 0;
  int dur = doc["dur"] | 300;
  ChSlot* s = findByPin(pin);
  if (!s) return;
  if (!strcmp(op, "on")) { s->pulseOffAt = 0; writeRelay(*s, true); }
  else if (!strcmp(op, "off")) { s->pulseOffAt = 0; writeRelay(*s, false); }
  else if (!strcmp(op, "toggle")) { s->pulseOffAt = 0; writeRelay(*s, !s->state); }
  else if (!strcmp(op, "pulse")) { writeRelay(*s, true); s->pulseOffAt = millis() + constrain(dur, 20, 10000); }
  else if (!strcmp(op, "pwm")) { s->pulseOffAt = 0; analogWrite(s->pin, map(constrain(val, 0, 100), 0, 100, 0, 255)); }
  sendHeartbeat();
}
void onRecv(uint8_t*, uint8_t* d, uint8_t len) {
  if (!d || len == 0 || len >= 240) return;
  char buf[241]; memcpy(buf, d, len); buf[len] = '\\0';
  handleMsg(buf);
}
void setup() {
  Serial.begin(115200);
  for (int i = 0; i < CH_COUNT; i++) {
    digitalWrite(g_ch[i].pin, RELAY_ACTIVE_LOW ? HIGH : LOW);
    pinMode(g_ch[i].pin, OUTPUT);
    g_ch[i].state = false;
    if (g_ch[i].btnPin >= 0) pinMode(g_ch[i].btnPin, INPUT_PULLUP);
  }
  if (MASTER_BTN_PIN >= 0) pinMode(MASTER_BTN_PIN, INPUT_PULLUP);
  WiFi.mode(WIFI_STA); WiFi.disconnect();
  wifi_set_channel(DEFAULT_CHANNEL);
  if (esp_now_init() != 0) { Serial.println("esp_now_init failed"); return; }
  esp_now_set_self_role(ESP_NOW_ROLE_COMBO);
  esp_now_register_recv_cb(onRecv);
  esp_now_add_peer(BCAST_MAC, ESP_NOW_ROLE_COMBO, DEFAULT_CHANNEL, NULL, 0);
  Serial.printf("\\n=== OffVoice Node: %s (ID=%d, ESP8266, CH=%d) ===\\nMAC: %s\\n", NODE_NAME, NODE_ID, DEFAULT_CHANNEL, WiFi.macAddress().c_str());
  sendHeartbeat();
}
void loop() {
  unsigned long now = millis();
  if (now - g_lastHb >= HEARTBEAT_MS) { g_lastHb = now; sendHeartbeat(); }
  for (int i = 0; i < CH_COUNT; i++) {
    if (g_ch[i].btnPin >= 0) {
      int r = digitalRead(g_ch[i].btnPin);
      if (r != g_ch[i].lastBtnRead) { g_ch[i].lastDebounceMs = now; g_ch[i].lastBtnRead = r; }
      if ((now - g_ch[i].lastDebounceMs) > DEBOUNCE_MS && r != g_ch[i].stableBtn) {
        g_ch[i].stableBtn = r;
        if (r == LOW) { g_ch[i].pulseOffAt = 0; writeRelay(g_ch[i], !g_ch[i].state); sendHeartbeat(); }
      }
    }
    if (g_ch[i].pulseOffAt && (long)(now - g_ch[i].pulseOffAt) >= 0) {
      g_ch[i].pulseOffAt = 0; writeRelay(g_ch[i], false); sendHeartbeat();
    }
    if (g_ch[i].autoOffAt && (long)(now - g_ch[i].autoOffAt) >= 0) {
      g_ch[i].autoOffAt = 0; writeRelay(g_ch[i], false); sendHeartbeat();
    }
  }
  delay(8);
}
`;
  }
  return `/*
 * OffVoice Multi-Channel ESP-NOW Node — ${safeName} (ID: ${nd.id}, Board: ${nd.board})
 * Hub MAC: ${hubMac} | Channel: ${ch} | Channels: ${nd.channels.length}
 * Features: 2-Way ON/OFF Heartbeat, Power-Cut Recovery (mode=${nd.boot_mode}),
 *           Offline Auto-Off Timers, Push Buttons & Optional Master Button
 * Requires: ArduinoJson library
 */
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <ArduinoJson.h>
#include <Preferences.h>

#define NODE_ID          ${nd.id}
#define NODE_NAME        "${safeName}"
#define DEFAULT_CHANNEL  ${ch}
#define RELAY_ACTIVE_LOW ${nd.active_low ? 1 : 0}
#define BOOT_MODE        ${nd.boot_mode} // 0=All OFF, 1=All ON, 2=Restore Last State
#define MASTER_BTN_PIN   ${nd.master_btn_pin ?? -1} // dbl-click: toggle CH1, hold 3s: ALL OFF
#define HEARTBEAT_MS     10000
#define DEBOUNCE_MS      50

// Broadcast heartbeat works in ALL Hub Wi-Fi modes (SoftAP MAC, STA MAC, AP+STA)
const uint8_t BCAST_MAC[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
const uint8_t HUB_MAC[6] = { ${macBytes} }; // reference only
Preferences g_prefs;

struct ChSlot {
  int pin;
  int btnPin;
  unsigned long timerS;
  const char* label;
  bool state;
  unsigned long pulseOffAt;
  unsigned long autoOffAt;
  int lastBtnRead;
  int stableBtn;
  unsigned long lastDebounceMs;
};

static ChSlot g_ch[] = {
${chLines}
};
static const int CH_COUNT = ${nd.channels.length};
static unsigned long g_lastHb = 0;
static int g_mLast = HIGH, g_mStable = HIGH;
static unsigned long g_mDeb = 0, g_mDownAt = 0, g_mLastClick = 0;
static bool g_mLongFired = false;

static uint32_t getStateMask() {
  uint32_t m = 0;
  for (int i = 0; i < CH_COUNT && i < 32; i++) if (g_ch[i].state) m |= (1UL << i);
  return m;
}
static void saveStateMask() {
  if (BOOT_MODE == 2) g_prefs.putUInt("mask", getStateMask());
}
static void writeRelay(ChSlot& s, bool on, bool persist = true) {
  s.state = on;
  digitalWrite(s.pin, on ? (RELAY_ACTIVE_LOW ? LOW : HIGH) : (RELAY_ACTIVE_LOW ? HIGH : LOW));
  if (on && s.timerS > 0) s.autoOffAt = millis() + (s.timerS * 1000UL);
  else if (!on) s.autoOffAt = 0;
  if (persist) saveStateMask();
}
static ChSlot* findByPin(int pin) {
  for (int i = 0; i < CH_COUNT; i++) if (g_ch[i].pin == pin) return &g_ch[i];
  return nullptr;
}
static void sendHeartbeat() {
  char msg[128];
  int n = snprintf(msg, sizeof(msg), "{\\"v\\":1,\\"hb\\":1,\\"id\\":%d,\\"name\\":\\"%s\\",\\"st\\":%lu}", NODE_ID, NODE_NAME, (unsigned long)getStateMask());
  esp_now_send(BCAST_MAC, (const uint8_t*)msg, n);
}
static void allOff() {
  for (int i = 0; i < CH_COUNT; i++) { g_ch[i].pulseOffAt = 0; writeRelay(g_ch[i], false, false); }
  saveStateMask();
  Serial.println("[MASTER] ALL RELAYS OFF");
  sendHeartbeat();
}
static void handleMsg(const char* json) {
  StaticJsonDocument<256> doc;
  if (deserializeJson(doc, json)) return;
  int id = doc["id"] | 0;
  if (id != 0 && id != NODE_ID) return;
  const char* op = doc["op"] | "";
  if (!op[0]) return;
  if (CH_COUNT == 0) return;
  int pin = doc["pin"] | g_ch[0].pin;
  int val = doc["val"] | 0;
  int dur = doc["dur"] | 300;
  ChSlot* s = findByPin(pin);
  if (!s) {
    pinMode(pin, OUTPUT);
    if (!strcmp(op, "on")) digitalWrite(pin, RELAY_ACTIVE_LOW ? LOW : HIGH);
    else if (!strcmp(op, "off")) digitalWrite(pin, RELAY_ACTIVE_LOW ? HIGH : LOW);
    return;
  }
  if (!strcmp(op, "on")) { s->pulseOffAt = 0; writeRelay(*s, true); }
  else if (!strcmp(op, "off")) { s->pulseOffAt = 0; writeRelay(*s, false); }
  else if (!strcmp(op, "toggle")) { s->pulseOffAt = 0; writeRelay(*s, !s->state); }
  else if (!strcmp(op, "pulse")) { writeRelay(*s, true, false); s->pulseOffAt = millis() + constrain(dur, 20, 10000); }
  else if (!strcmp(op, "pwm")) { s->pulseOffAt = 0; analogWrite(s->pin, map(constrain(val, 0, 100), 0, 100, 0, 255)); }
  else if (!strcmp(op, "servo")) {
    int pu = map(constrain(val, 0, 180), 0, 180, 500, 2400);
    for (int i = 0; i < 15; i++) { digitalWrite(s->pin, HIGH); delayMicroseconds(pu); digitalWrite(s->pin, LOW); delayMicroseconds(20000 - pu); }
  }
  Serial.printf("[NODE %s] %s (%d) -> %s\\n", NODE_NAME, s->label, s->pin, op);
  sendHeartbeat();
}
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
void onRecv(const esp_now_recv_info_t*, const uint8_t* d, int len) {
#else
void onRecv(const uint8_t*, const uint8_t* d, int len) {
#endif
  if (!d || len <= 0 || len >= 240) return;
  char buf[241]; memcpy(buf, d, len); buf[len] = '\\0';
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
    if (bootOn && g_ch[i].timerS > 0) g_ch[i].autoOffAt = millis() + (g_ch[i].timerS * 1000UL);
    if (g_ch[i].btnPin >= 0) pinMode(g_ch[i].btnPin, INPUT_PULLUP);
  }
  if (MASTER_BTN_PIN >= 0) pinMode(MASTER_BTN_PIN, INPUT_PULLUP);
  WiFi.mode(WIFI_STA); WiFi.disconnect();
  esp_wifi_set_channel(DEFAULT_CHANNEL, WIFI_SECOND_CHAN_NONE);
  // esp_wifi_set_max_tx_power(34); // 8.5 dBm fix if ESP32-C3 SuperMini heartbeats fail
  Serial.printf("\\n=== OffVoice Node: %s (ID=%d, CH=%d, CHs=%d, Boot=%d) ===\\nMAC: %s\\n", NODE_NAME, NODE_ID, DEFAULT_CHANNEL, CH_COUNT, BOOT_MODE, WiFi.macAddress().c_str());
  if (esp_now_init() != ESP_OK) { Serial.println("esp_now_init failed"); return; }
  esp_now_register_recv_cb(onRecv);
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, BCAST_MAC, 6);
  peer.channel = DEFAULT_CHANNEL; peer.encrypt = false;
  esp_now_add_peer(&peer);
  sendHeartbeat();
}
void loop() {
  unsigned long now = millis();
  if (now - g_lastHb >= HEARTBEAT_MS) { g_lastHb = now; sendHeartbeat(); }
  // Master physical button: double-click toggles CH1, hold 3s turns ALL OFF
  if (MASTER_BTN_PIN >= 0) {
    int mr = digitalRead(MASTER_BTN_PIN);
    if (mr != g_mLast) { g_mDeb = now; g_mLast = mr; }
    if ((now - g_mDeb) > DEBOUNCE_MS && mr != g_mStable) {
      g_mStable = mr;
      if (mr == LOW) { g_mDownAt = now; g_mLongFired = false; }
      else if (!g_mLongFired) {
        if (g_mLastClick && (now - g_mLastClick) < 450) {
          g_mLastClick = 0;
          if (CH_COUNT > 0) { g_ch[0].pulseOffAt = 0; writeRelay(g_ch[0], !g_ch[0].state); sendHeartbeat(); }
        } else g_mLastClick = now;
      }
    }
    if (g_mStable == LOW && !g_mLongFired && (now - g_mDownAt) >= 3000) {
      g_mLongFired = true; allOff();
    }
  }
  for (int i = 0; i < CH_COUNT; i++) {
    if (g_ch[i].btnPin >= 0) {
      int r = digitalRead(g_ch[i].btnPin);
      if (r != g_ch[i].lastBtnRead) { g_ch[i].lastDebounceMs = now; g_ch[i].lastBtnRead = r; }
      if ((now - g_ch[i].lastDebounceMs) > DEBOUNCE_MS && r != g_ch[i].stableBtn) {
        g_ch[i].stableBtn = r;
        if (r == LOW) {
          g_ch[i].pulseOffAt = 0;
          writeRelay(g_ch[i], !g_ch[i].state);
          Serial.printf("[BTN] %s -> %s\\n", g_ch[i].label, g_ch[i].state ? "ON" : "OFF");
          sendHeartbeat();
        }
      }
    }
    if (g_ch[i].pulseOffAt && (long)(now - g_ch[i].pulseOffAt) >= 0) {
      g_ch[i].pulseOffAt = 0; writeRelay(g_ch[i], false, false); sendHeartbeat();
    }
    if (g_ch[i].autoOffAt && (long)(now - g_ch[i].autoOffAt) >= 0) {
      g_ch[i].autoOffAt = 0; writeRelay(g_ch[i], false);
      Serial.printf("[TIMER] %s auto-OFF\\n", g_ch[i].label);
      sendHeartbeat();
    }
  }
  delay(8);
}
`;
}

function renderNodesView() {
  const grid = $("nodesGrid");
  if (!grid) return;
  if ($("hubMacBadge")) $("hubMacBadge").textContent = "HUB: " + (nodesStatus.hub_mac || "--");
  if ($("hubChBadge")) $("hubChBadge").textContent = "CH: " + (nodesStatus.channel || 1);

  if (!usbConnected || !usbCfg) {
    grid.innerHTML = `<div class="empty-state surface-card"><p>Connect your OffVoice hub in <b>Command Studio (USB Serial)</b> to create nodes, configure multi-channel relays + push buttons &amp; copy custom <code>.ino</code> sketches. Need an Official WLED remote or standalone ESP-NOW code? Open <a href="./espnow-generator.html" target="_blank" rel="noopener" style="color:var(--accent)"><b>WLED / ESP-NOW Code Generator ↗</b></a>.</p></div>`;
    $("discoveredBox")?.classList.add("hidden");
    return;
  }

  const liveMap = new Map((nodesStatus.nodes || []).map((n) => [n.id, n]));
  const nodes = (usbCfg.nodes || []).map(normalizeNode);
  let anyConflict = false;

  if (!nodes.length) {
    grid.innerHTML = `<div class="empty-state surface-card"><p>No ESP-NOW nodes created yet. Click <b>+ Create Node</b> above to add your first wireless room node!</p></div>`;
    if ($("btnNodeSave")) $("btnNodeSave").disabled = !usbConnected;
  } else {
    grid.innerHTML = nodes
      .map((nd, i) => {
        const live = liveMap.get(nd.id);
        const online = !!live?.online;
        const cf = checkNodeConflicts(nd);
        if (cf.errors.length) anyConflict = true;
        const stText = online
          ? `ONLINE · ${live.rssi} dBm · ${live.last_seen_s}s ago`
          : live && live.last_seen_s >= 0
          ? `OFFLINE · ${live.last_seen_s}s ago`
          : "WAITING HEARTBEAT";
        const autoMac = live?.live_mac && !nd.mac ? `Auto: ${live.live_mac}` : "Blank = Auto / Broadcast";
        const stateMask = Number(live?.state_mask || 0);
        const allowZero = nd.role === "sensor" || nd.role === "remote";
        const sens = live?.sensors;
        const sensParts = [];
        if (sens) {
          if (typeof sens.temp === "number") sensParts.push(`Temp: <b>${sens.temp.toFixed(1)}°C</b>`);
          if (typeof sens.hum === "number") sensParts.push(`Hum: <b>${sens.hum.toFixed(0)}%</b>`);
          if (typeof sens.pir === "number") sensParts.push(`PIR: <b>${sens.pir ? "MOTION" : "Clear"}</b>`);
          if (typeof sens.lux === "number") sensParts.push(`Lux: <b>${sens.lux}</b>`);
          if (typeof sens.bat === "number") sensParts.push(`Bat: <b>${sens.bat}%</b>`);
          if (sens.sens) sensParts.push(esc(sens.sens));
        }
        const sensHtml = (sensParts.length || nd.role === "sensor" || nd.role === "multi")
          ? `<div style="margin:8px 0;padding:8px 10px;border:1px solid var(--border);border-radius:8px;background:var(--surface-2,transparent);font-size:11px" class="mono">${sensParts.length ? sensParts.join(" &nbsp;&middot;&nbsp; ") : `<span style="color:var(--muted)">Waiting for sensor JSON heartbeat (temp, hum, pir, lux, bat, sens)...</span>`}</div>`
          : "";
        const chHtml = nd.channels.length
          ? nd.channels
          .map(
            (c, ci) => {
              const isOn = online && !!(stateMask & (1 << ci));
              const stateBadge = online
                ? `<span class="node-ch-state mono ${isOn ? "online" : ""}">${isOn ? "ON" : "OFF"}</span>`
                : "";
              return `<div class="node-ch-row ${cf.chErr.has(ci) ? "has-err" : ""}">
                <div class="node-ch-top">
                  <div class="node-ch-meta">
                    <span class="node-ch-idx mono">CH${ci + 1}</span>
                    ${stateBadge}
                  </div>
                  <div class="node-ch-btns">
                    <button class="btn success btn-xs" data-ntest="${i}" data-ctpin="${c.pin}" data-nop="1" title="Turn ON">ON</button>
                    <button class="btn ghost btn-xs" data-ntest="${i}" data-ctpin="${c.pin}" data-nop="0" title="Turn OFF">OFF</button>
                    <button class="btn ghost btn-xs" data-ntest="${i}" data-ctpin="${c.pin}" data-nop="2" title="Toggle">T</button>
                    ${(nd.channels.length > 1 || allowZero) ? `<button class="btn danger btn-xs" data-cdel="${i}" data-cidx="${ci}" title="Remove channel">&#x2715;</button>` : ""}
                  </div>
                </div>
                <div class="node-ch-inputs">
                  <div><label>Label</label><input data-nidx="${i}" data-cidx="${ci}" data-ck="label" value="${esc(c.label || "")}" placeholder="Light" /></div>
                  <div><label>Out GPIO</label><input type="number" min="0" max="48" data-nidx="${i}" data-cidx="${ci}" data-ck="pin" value="${c.pin ?? 4}" /></div>
                  <div><label>Btn (-1 off)</label><input type="number" min="-1" max="48" data-nidx="${i}" data-cidx="${ci}" data-ck="btn_pin" value="${c.btn_pin ?? -1}" /></div>
                  <div><label>Timer (s)</label><input type="number" min="0" max="86400" data-nidx="${i}" data-cidx="${ci}" data-ck="timer_s" value="${c.timer_s ?? 0}" /></div>
                </div>
              </div>`;
            }
          )
          .join("")
          : `<div class="node-ch-row mono" style="padding:8px 10px;color:var(--muted);font-size:11px">0 outputs — running as <b>${esc(nd.role)}</b> node. Click <b>+ Add Output</b> if you want relays/LEDs too.</div>`;
        const wireRows = nd.channels
          .map((c, ci) => `<tr><td>CH${ci + 1} ${esc(c.label || "Relay")}</td><td class="mono">GPIO ${c.pin}</td><td class="mono">${Number(c.btn_pin) >= 0 ? `GPIO ${c.btn_pin} &harr; GND` : "None"}</td><td class="mono">${Number(c.timer_s) > 0 ? `${c.timer_s}s auto-off` : "-"}</td></tr>`)
          .join("") + (Number(nd.master_btn_pin) >= 0 ? `<tr><td>Master Button</td><td class="mono">dbl=CH1, 3s=ALL OFF</td><td class="mono">GPIO ${nd.master_btn_pin} &harr; GND</td><td>Failsafe</td></tr>` : "");
        return `<div class="node-card ${online ? "is-online" : ""}">
          <div class="node-head">
            <div class="node-title-row">
              <span class="node-dot ${online ? "online" : ""}"></span>
              <span class="node-id-badge mono">#${nd.id}</span>
              <strong>${esc(nd.name || "Node " + nd.id)}</strong>
              <span class="pin-chip mono" style="font-size:9px">${esc(nd.board)}</span>
            </div>
            <span class="node-status-pill mono ${online ? "online" : ""}">${esc(stText)}</span>
          </div>
          <div class="node-fields-grid">
            <div><label>Room / Node Name</label><input data-nidx="${i}" data-nk="name" value="${esc(nd.name || "")}" placeholder="e.g. Kitchen" /></div>
            <div><label>Board Type</label><select data-nidx="${i}" data-nk="board"><option value="esp32s3" ${nd.board === "esp32s3" ? "selected" : ""}>ESP32-S3</option><option value="esp32" ${nd.board === "esp32" ? "selected" : ""}>ESP32 Classic</option><option value="esp32c3" ${nd.board === "esp32c3" ? "selected" : ""}>ESP32-C3</option><option value="esp8266" ${nd.board === "esp8266" ? "selected" : ""}>ESP8266</option></select></div>
            <div><label>Node Role</label><select data-nidx="${i}" data-nk="role"><option value="relay" ${nd.role === "relay" ? "selected" : ""}>Relay / Output</option><option value="sensor" ${nd.role === "sensor" ? "selected" : ""}>Sensor Node</option><option value="remote" ${nd.role === "remote" ? "selected" : ""}>Button / Remote</option><option value="multi" ${nd.role === "multi" ? "selected" : ""}>Mixed (Out + Sensor)</option></select></div>
            <div><label>Channels (${allowZero ? "0" : "1"}–${MAX_NODE_CH})</label><select data-nch="${i}">${Array.from({ length: allowZero ? MAX_NODE_CH + 1 : MAX_NODE_CH }, (_, idx) => { const k = allowZero ? idx : idx + 1; return `<option value="${k}" ${nd.channels.length === k ? "selected" : ""}>${k === 0 ? "0 (No Relay)" : `${k} Output${k === 1 ? "" : "s"}`}</option>`; }).join("")}</select></div>
            <div class="span-full"><label>MAC (${esc(autoMac)})</label><input data-nidx="${i}" data-nk="mac" value="${esc(nd.mac || "")}" placeholder="AA:BB:CC:DD:EE:FF" /></div>
            <div><label>Output Polarity</label><select data-nidx="${i}" data-nk="active_low"><option value="false" ${!nd.active_low ? "selected" : ""}>Active HIGH</option><option value="true" ${nd.active_low ? "selected" : ""}>Active LOW</option></select></div>
            <div><label>Power-Cut Recovery</label><select data-nidx="${i}" data-nk="boot_mode"><option value="0" ${nd.boot_mode === 0 ? "selected" : ""}>All OFF (Safe)</option><option value="1" ${nd.boot_mode === 1 ? "selected" : ""}>All ON</option><option value="2" ${nd.boot_mode === 2 ? "selected" : ""}>Restore Last State</option></select></div>
            <div class="span-full"><label>Master Btn (-1 off)</label><input type="number" min="-1" max="48" data-nidx="${i}" data-nk="master_btn_pin" value="${nd.master_btn_pin ?? -1}" /></div>
          </div>
          ${sensHtml}
          <div class="node-ch-head">
            <span class="field-group-title mono" style="margin:0">OUTPUTS, BUTTONS &amp; TIMERS (${nd.channels.length}/${MAX_NODE_CH})</span>
            ${nd.channels.length < MAX_NODE_CH ? `<button class="btn ghost btn-xs" data-cadd="${i}">+ Add Output</button>` : ""}
          </div>
          <div class="node-ch-list">${chHtml}</div>
          ${cf.errors.length ? `<div class="node-err mono">${cf.errors.map(esc).join("<br>")}</div>` : ""}
          ${cf.warnings.length ? `<div class="node-warn mono">${cf.warnings.map(esc).join(" · ")}</div>` : ""}
          <details class="node-wiring"><summary class="mono">Wiring Table (${esc(nd.board)})</summary><div class="table-wrap" style="margin-top:6px"><table><thead><tr><th>Channel</th><th>Relay IN</th><th>Button</th><th>Timer</th></tr></thead><tbody>${wireRows}</tbody></table></div></details>
          <div class="node-actions">
            <button class="btn primary btn-xs" data-ncopy="${i}">Copy .ino</button>
            <button class="btn ghost btn-xs" data-ndl="${i}">Download .ino</button>
            <button class="btn danger btn-xs" data-ndel="${i}" style="margin-left:auto">Delete Node</button>
          </div>
        </div>`;
      })
      .join("");

    if ($("btnNodeSave")) $("btnNodeSave").disabled = !usbConnected || anyConflict;

    grid.querySelectorAll("[data-nk]").forEach((el) => {
      const sync = () => {
        const idx = +el.dataset.nidx;
        const k = el.dataset.nk;
        if (k === "active_low") usbCfg.nodes[idx].active_low = el.value === "true";
        else if (k === "boot_mode" || k === "master_btn_pin") {
          usbCfg.nodes[idx][k] = el.value === "" ? (k === "master_btn_pin" ? -1 : 0) : Number(el.value);
          renderNodesView();
          return;
        } else if (k === "board" || k === "role") {
          usbCfg.nodes[idx][k] = el.value;
          if (k === "role" && (el.value === "sensor" || el.value === "remote")) {
            // Let user keep or drop channels freely; default stays untouched unless they pick 0
          } else if (k === "role" && usbCfg.nodes[idx].channels.length === 0) {
            resizeNodeChannels(usbCfg.nodes[idx], 1);
          }
          renderNodesView();
          renderUsbCommands();
          return;
        } else usbCfg.nodes[idx][k] = el.value;
        if (k === "name") renderUsbCommands();
      };
      el.addEventListener("input", sync);
      el.addEventListener("change", sync);
    });
    grid.querySelectorAll("[data-ck]").forEach((el) => {
      const sync = () => {
        const ni = +el.dataset.nidx;
        const ci = +el.dataset.cidx;
        const k = el.dataset.ck;
        if (k === "label") {
          usbCfg.nodes[ni].channels[ci].label = el.value;
        } else {
          usbCfg.nodes[ni].channels[ci][k] = el.value === "" ? -1 : Number(el.value);
          if (ci === 0 && k === "pin") usbCfg.nodes[ni].default_pin = usbCfg.nodes[ni].channels[0].pin;
          renderNodesView();
        }
        renderUsbCommands();
      };
      el.addEventListener("change", sync);
      if (el.dataset.ck === "label") el.addEventListener("input", sync);
    });
    grid.querySelectorAll("[data-nch]").forEach((el) =>
      el.addEventListener("change", () => {
        resizeNodeChannels(usbCfg.nodes[+el.dataset.nch], +el.value);
        renderNodesView();
        renderUsbCommands();
      })
    );
    grid.querySelectorAll("[data-cadd]").forEach((el) =>
      el.addEventListener("click", () => {
        const nd = usbCfg.nodes[+el.dataset.cadd];
        if (nd.channels.length >= MAX_NODE_CH) return;
        resizeNodeChannels(nd, nd.channels.length + 1);
        renderNodesView();
        renderUsbCommands();
      })
    );
    grid.querySelectorAll("[data-cdel]").forEach((el) =>
      el.addEventListener("click", () => {
        const nd = usbCfg.nodes[+el.dataset.cdel];
        nd.channels.splice(+el.dataset.cidx, 1);
        nd.default_pin = nd.channels[0]?.pin ?? 4;
        renderNodesView();
        renderUsbCommands();
      })
    );
    grid.querySelectorAll("[data-ntest]").forEach((el) =>
      el.addEventListener("click", () => {
        const nd = usbCfg.nodes[+el.dataset.ntest];
        serialClient
          ?.send({
            cmd: "test_action",
            action: { type: "espnow", node_id: nd.id, mac: nd.mac || "", pin: +el.dataset.ctpin, op: +el.dataset.nop },
          })
          .catch((e) => toast(e.message, false));
      })
    );
    grid.querySelectorAll("[data-ncopy]").forEach((el) =>
      el.addEventListener("click", async () => {
        const nd = usbCfg.nodes[+el.dataset.ncopy];
        try {
          await navigator.clipboard.writeText(generateNodeIno(nd));
          toast(`Copied ${nd.channels.length}-CH .ino for ${nd.name || "Node " + nd.id}!`);
        } catch (e) {
          toast("Clipboard blocked — use Download .ino", false);
        }
      })
    );
    grid.querySelectorAll("[data-ndl]").forEach((el) =>
      el.addEventListener("click", () => {
        const nd = usbCfg.nodes[+el.dataset.ndl];
        const slug = String(nd.name || `node_${nd.id}`).toLowerCase().replace(/[^a-z0-9]+/g, "_");
        const blob = new Blob([generateNodeIno(nd)], { type: "text/plain" });
        const a = document.createElement("a");
        a.href = URL.createObjectURL(blob);
        a.download = `offvoice_${slug}.ino`;
        a.click();
        URL.revokeObjectURL(a.href);
        toast(`Downloaded offvoice_${slug}.ino`);
      })
    );
    grid.querySelectorAll("[data-ndel]").forEach((el) =>
      el.addEventListener("click", () => {
        usbCfg.nodes.splice(+el.dataset.ndel, 1);
        renderNodesView();
        renderUsbCommands();
      })
    );
  }

  const disc = nodesStatus.discovered || [];
  const dbox = $("discoveredBox");
  const dlist = $("discoveredList");
  if (dbox && dlist) {
    if (disc.length) {
      dbox.classList.remove("hidden");
      dlist.innerHTML = disc
        .map(
          (d, i) => `<div class="disc-row">
            <div>
              <strong class="mono">${esc(d.name || "Unknown Node")}</strong>
              <div class="card-subtext mono">${esc(d.mac)} · ${d.rssi} dBm · ${d.last_seen_s}s ago</div>
            </div>
            <button class="btn primary btn-xs" data-dadd="${i}">+ Add Node</button>
          </div>`
        )
        .join("");
      dlist.querySelectorAll("[data-dadd]").forEach((el) =>
        el.addEventListener("click", () => {
          const d = disc[+el.dataset.dadd];
          usbCfg.nodes = usbCfg.nodes || [];
          if (usbCfg.nodes.length >= MAX_NODES) return toast(`Max ${MAX_NODES} nodes`, false);
          const nextId = usbCfg.nodes.reduce((m, n) => Math.max(m, n.id || 0), 0) + 1;
          usbCfg.nodes.push({ id: nextId, name: d.name || `Node ${nextId}`, mac: d.mac, default_pin: 2, active_low: false });
          renderNodesView();
          renderUsbCommands();
          toast(`Added ${d.name || d.mac} — click Save Nodes!`);
        })
      );
    } else {
      dbox.classList.add("hidden");
    }
  }
}

function handleSerialMessage(msg) {
  if (msg.type === "config" && msg.data) {
    usbCfg = msg.data;
    usbCfg.nodes = usbCfg.nodes || [];
    usbCfg.scenes = usbCfg.scenes || [];
    fillUsbForms(usbCfg);
    renderNodesView();
    renderScenesView();
    toast("Loaded config from ESP32-S3!");
  } else if (msg.type === "status" && msg.data) {
    const s = msg.data;
    const rms = Number(s.mic_rms || 0);
    $("uWn").textContent = s.wakenet || "-";
    $("uCmds").textContent = s.active_commands;
    $("uLast").textContent = s.last_command ? `${s.last_command} (${Math.round((s.last_prob || 0) * 100)}%)` : "-";
    $("uRms").textContent = Math.round(rms);
    $("uRmsFill").style.width = Math.min(100, Math.round(rms / 45)) + "%";
    $("uIp").textContent = s.sta_ip ? s.sta_ip : `${s.ap_ssid} (${s.ap_ip})`;
    if ($("uMac") && s.espnow_mac) {
      $("uMac").textContent = `${s.espnow_mac} (CH ${s.wifi_channel ?? 1})`;
    }
    const eb = $("uErrBanner");
    if (eb) {
      if (Array.isArray(s.reload_errors) && s.reload_errors.length) {
        eb.textContent = "Unrecognized phrases skipped by G2P: " + s.reload_errors.join(", ");
        eb.classList.remove("hidden");
      } else {
        eb.classList.add("hidden");
      }
    }
    drawMicGraph(rms);
  } else if (msg.type === "config_saved") {
    serialBusy = false;
    if (msg.ok) {
      toast(msg.reboot_required ? "Saved! Reboot ESP32 for Wi-Fi/Mic pin changes." : "Saved & applied live!");
      serialClient?.send({ cmd: "get_config" }).catch(() => {});
    } else toast("Save failed: " + (msg.error || "unknown"), false);
  } else if (msg.type === "test_result") {
    toast(msg.ok ? "Action executed on ESP32!" : "Test failed: " + (msg.error || ""), msg.ok);
  } else if (msg.type === "event") {
    appendLog("usbLog", `[${(msg.kind || "INFO").toUpperCase()}] ${msg.text || ""} ${msg.prob ? `(${Math.round(msg.prob * 100)}%)` : ""}`);
  } else if (msg.type === "reset_ok") {
    serialBusy = false;
    toast("Factory reset complete");
    serialClient?.send({ cmd: "get_config" }).catch(() => {});
  } else if (msg.type === "mic_test" && msg.data) {
    serialBusy = false;
    const d = msg.data;
    const box = $("micDiagBox");
    box.classList.remove("hidden");
    const pal = getThemeColors();
    const color = d.verdict === "OK" ? pal.success : d.verdict === "TOO_QUIET" ? pal.warn : pal.danger;
    box.innerHTML = `<div class="row-between"><strong style="color:${color}">Mic Test: ${esc(d.verdict)}</strong><span class="muted mono">BCLK=${esc(d.bclk)} WS=${esc(d.ws)} DIN=${esc(d.din)} Gain=${esc(d.gain_pct)}%</span></div>
      <p style="margin:6px 0 8px;font-size:13px">${esc(d.hint)}</p>
      <div class="muted mono">LEFT: RMS=${Number(d.left.rms).toFixed(1)} PCM=[${d.left.pcm_min}, ${d.left.pcm_max}] Zero=${d.left.zero_pct}% | RIGHT: RMS=${Number(d.right.rms).toFixed(1)} PCM=[${d.right.pcm_min}, ${d.right.pcm_max}] Zero=${d.right.zero_pct}%</div>`;
    appendLog("usbLog", `[MIC_TEST] ${d.verdict} | L_RMS=${Number(d.left.rms).toFixed(1)} R_RMS=${Number(d.right.rms).toFixed(1)} | ${d.hint}`);
  } else if (msg.type === "led" && msg.data) {
    fillUsbLedForm(msg.data);
  } else if (msg.type === "led_saved") {
    if (!msg.ok) toast("LED error: " + (msg.error || "failed"), false);
  } else if (msg.type === "nodes" && msg.data) {
    nodesStatus = msg.data;
    renderNodesView();
  } else if (msg.type === "speaker" && msg.data) {
    renderSpeakerStatus(msg.data);
  } else if (msg.type === "speaker_saved") {
    toast(msg.ok ? "Voiceprint settings updated!" : "Speaker update failed", msg.ok);
    serialClient?.send({ cmd: "get_speaker" }).catch(() => {});
  } else if (msg.type === "speaker_enroll") {
    toast(msg.ok ? "Enrolling — speak normally for 2.8s!" : "Enroll failed", msg.ok);
    if ($("spkBadge")) $("spkBadge").textContent = "ENROLLING — SPEAK NOW...";
    setTimeout(() => serialClient?.send({ cmd: "get_speaker" }).catch(() => {}), 3100);
  } else if (msg.type === "speaker_reset") {
    toast(msg.ok ? "Voiceprint cleared (Guest Mode)" : "Reset failed", msg.ok);
    serialClient?.send({ cmd: "get_speaker" }).catch(() => {});
  }
}

function renderSpeakerStatus(s) {
  if (!s) return;
  const badge = $("spkBadge");
  const modeNames = ["GUEST (OFF)", "MEDIUM (72%)", "STRICT (82%)"];
  if (badge) {
    badge.textContent = s.enrolling
      ? "ENROLLING — SPEAK NOW..."
      : s.enrolled
      ? `ENROLLED (${s.samples}/${s.target_samples}) · ${modeNames[s.mode] || "OFF"}${s.locked ? " · LOCKED" : ""}`
      : `NOT ENROLLED (${s.samples}/${s.target_samples}) · GUEST`;
  }
  if ($("spkMatchTxt")) {
    const sc = Math.round(Number(s.last_score || 0) * 100);
    $("spkMatchTxt").textContent = s.enrolled ? `Last: ${sc > 0 ? sc + "%" : "--"} (${s.last_ok ? "OK" : "BLOCKED"}) · Adapted: ${s.adapt_count || 0}` : "Last: --";
  }
  if ($("btnSpkEnroll")) $("btnSpkEnroll").textContent = `Enroll Sample (${s.samples || 0}/${s.target_samples || 5})`;
  if ($("u_spk_mode")) $("u_spk_mode").value = String(s.mode ?? 0);
  if ($("u_spk_auto")) $("u_spk_auto").value = String(!!s.auto_learn);
  if ($("u_spk_lock")) $("u_spk_lock").value = String(!!s.locked);
}

$("btnUsbConnect").addEventListener("click", async () => {
  try {
    $("usbLog").textContent = "Connecting over USB Serial...";
    let client = null;
    client = new VoiceStudioSerial({
      onMessage: handleSerialMessage,
      onLog: (line) => appendLog("usbLog", line),
      onClose: () => {
        if (serialClient !== client) return;
        clearInterval(statusTimer);
        serialClient = null;
        usbCfg = null;
        setUsbUiConnected(false);
      },
    });
    await client.connect(115200);
    serialClient = client;
    setUsbUiConnected(true);
    await client.send({ cmd: "get_config" });
    await client.send({ cmd: "get_led" });
    await client.send({ cmd: "get_nodes" });
    await client.send({ cmd: "get_speaker" });
    await client.send({ cmd: "get_status" });
    clearInterval(statusTimer);
    statusTimer = setInterval(() => {
      if (!serialBusy && serialClient === client) {
        client.send({ cmd: "get_status" }).catch(() => {});
      }
    }, 250);
  } catch (e) {
    toast(e.message, false);
    appendLog("usbLog", "Error: " + e.message);
  }
});

$("btnUsbDisconnect").addEventListener("click", async () => {
  clearInterval(statusTimer);
  const old = serialClient;
  serialClient = null;
  usbCfg = null;
  await old?.disconnect();
  setUsbUiConnected(false);
});

$("btnUsbSave").addEventListener("click", async () => {
  if (!usbCfg || !serialClient) return;
  collectUsbForms();
  serialBusy = true;
  setTimeout(() => { serialBusy = false; }, 2500);
  await serialClient.send({ cmd: "set_config", data: usbCfg }).catch((e) => {
    serialBusy = false;
    toast("Save failed: " + e.message, false);
  });
});

$("btnUsbAddCmd").addEventListener("click", () => {
  if (!usbCfg) return;
  if ((usbCfg.commands || []).length >= MAX_COMMANDS) {
    toast(`Maximum ${MAX_COMMANDS} commands allowed.`, false);
    return;
  }
  const maxId = (usbCfg.commands || []).reduce((m, c) => Math.max(m, c.id || 0), 0);
  usbCfg.commands.push({
    id: maxId + 1,
    phrase: "new command",
    enabled: true,
    action: { type: "gpio_toggle", pin: 2, value: 100, angle: 90, freq_hz: 2000, duration_ms: 250, r: 0, g: 255, b: 0, num_leds: 1, effect: 0, speed: 128, intensity: 128, music_sync: false, op: 1, node_id: 0, mac: "" },
  });
  renderUsbCommands();
});

$("btnUsbMicTest").addEventListener("click", () => {
  if (!serialClient) return;
  serialBusy = true;
  setTimeout(() => { serialBusy = false; }, 3000);
  appendLog("usbLog", "Running mic diagnostic (probing LEFT & RIGHT I2S slots)...");
  serialClient.send({ cmd: "mic_test" }).catch((e) => {
    serialBusy = false;
    toast(e.message, false);
  });
});
$("btnUsbReload").addEventListener("click", () => {
  serialClient?.send({ cmd: "get_config" }).catch(() => {});
  serialClient?.send({ cmd: "get_led" }).catch(() => {});
});
$("btnUsbReset").addEventListener("click", () => {
  if (confirm("Reset all voice commands and settings to defaults?")) {
    serialBusy = true;
    setTimeout(() => { serialBusy = false; }, 2500);
    serialClient?.send({ cmd: "reset_config" }).catch(() => { serialBusy = false; });
  }
});
$("btnUsbReboot").addEventListener("click", () => serialClient?.send({ cmd: "reboot" }).catch(() => {}));

$("btnUsbLedPower")?.addEventListener("click", () => {
  usbLedState.power = !usbLedState.power;
  const pb = $("btnUsbLedPower");
  if (pb) {
    pb.textContent = "Power: " + (usbLedState.power ? "ON" : "OFF");
    pb.className = "btn btn-sm " + (usbLedState.power ? "success" : "danger");
  }
  applyUsbLed();
});
$("btnUsbLedApply")?.addEventListener("click", applyUsbLed);
["u_l_fx", "u_l_ms"].forEach((id) => $(id)?.addEventListener("change", applyUsbLed));
["u_l_col", "u_l_bri", "u_l_spd", "u_l_int"].forEach((id) => $(id)?.addEventListener("input", applyUsbLed));

document.querySelectorAll("[data-fbtest]").forEach((el) =>
  el.addEventListener("click", () => {
    if (!serialClient) return;
    serialClient.send({ cmd: "test_action", action: { type: "feedback", value: +el.dataset.fbtest } }).catch((e) => toast(e.message, false));
  })
);
$("btnNodeRefresh")?.addEventListener("click", () => {
  serialClient?.send({ cmd: "get_nodes" }).catch(() => {});
});
$("btnSpkEnroll")?.addEventListener("click", () => {
  if (!serialClient) return;
  serialClient.send({ cmd: "spk_enroll" }).catch((e) => toast(e.message, false));
});
$("btnSpkSave")?.addEventListener("click", () => {
  if (!serialClient) return;
  serialClient.send({
    cmd: "set_speaker",
    data: {
      mode: Number($("u_spk_mode")?.value ?? 0),
      auto_learn: $("u_spk_auto")?.value === "true",
      locked: $("u_spk_lock")?.value === "true",
    },
  }).catch((e) => toast(e.message, false));
});
$("btnSpkReset")?.addEventListener("click", () => {
  if (!serialClient || !confirm("Clear saved voiceprint and return to Guest Mode?")) return;
  serialClient.send({ cmd: "spk_reset" }).catch((e) => toast(e.message, false));
});
$("btnNodeAdd")?.addEventListener("click", () => {
  if (!usbCfg) return;
  usbCfg.nodes = usbCfg.nodes || [];
  if (usbCfg.nodes.length >= MAX_NODES) return toast(`Maximum ${MAX_NODES} nodes allowed.`, false);
  const nextId = usbCfg.nodes.reduce((m, n) => Math.max(m, n.id || 0), 0) + 1;
  usbCfg.nodes.push({
    id: nextId,
    name: `Room ${nextId}`,
    mac: "",
    default_pin: 4,
    active_low: false,
    channels: [
      { pin: 4, btn_pin: 13, label: "Light" },
      { pin: 5, btn_pin: 14, label: "Fan" },
    ],
  });
  renderNodesView();
  renderUsbCommands();
});
function renderScenesView() {
  const grid = $("scenesGrid");
  if (!grid) return;
  const scenes = usbCfg?.scenes || [];
  if (!usbConnected || !usbCfg) {
    grid.innerHTML = `<div class="empty-state"><p>Connect your hub in <b>Command Studio</b> to manage Scenes &amp; Macros.</p></div>`;
    return;
  }
  if (!scenes.length) {
    grid.innerHTML = `<div class="empty-state"><p>No scenes yet. Click <b>+ Create Scene</b> to build multi-action macros like "Good Night".</p></div>`;
    return;
  }
  grid.innerHTML = scenes
    .map((sc, si) => {
      const stepsHtml = (sc.steps || [])
        .map(
          (st, ki) => `<div class="node-ch-row" style="grid-template-columns:1.2fr 0.7fr 1.1fr 0.7fr auto">
            <div><label>Target</label><select data-si="${si}" data-ki="${ki}" data-sk="node_id"><option value="-1" ${st.node_id === -1 ? "selected" : ""}>Local Hub</option><option value="0" ${st.node_id === 0 ? "selected" : ""}>All Nodes</option>${(usbCfg.nodes || []).map((n) => `<option value="${n.id}" ${st.node_id === n.id ? "selected" : ""}>#${n.id} ${esc(n.name)}</option>`).join("")}</select></div>
            <div><label>Pin</label><input type="number" min="0" max="48" data-si="${si}" data-ki="${ki}" data-sk="pin" value="${st.pin ?? 4}" /></div>
            <div><label>Op</label><select data-si="${si}" data-ki="${ki}" data-sk="op">${SCENE_OPS.map(([k, n]) => `<option value="${k}" ${st.op === k ? "selected" : ""}>${n}</option>`).join("")}</select></div>
            <div><label>Val</label><input type="number" min="0" max="255" data-si="${si}" data-ki="${ki}" data-sk="val" value="${st.val ?? 0}" /></div>
            <button class="btn danger btn-xs" data-sdelstep="${si}" data-ki="${ki}" style="align-self:end">&#x2715;</button>
          </div>`
        )
        .join("");
      return `<div class="node-card">
        <div class="node-head"><div class="node-title-row"><span class="node-id-badge mono">S${sc.id}</span><input data-si="${si}" data-sname="1" value="${esc(sc.name || "Scene")}" style="width:150px" /></div><button class="btn success btn-xs" data-srun="${si}">Run</button></div>
        <div class="node-ch-list">${stepsHtml}</div>
        <div class="node-actions">
          ${(sc.steps || []).length < MAX_SCENE_STEPS ? `<button class="btn ghost btn-xs" data-saddstep="${si}">+ Step</button>` : ""}
          <button class="btn danger btn-xs" data-sdel="${si}" style="margin-left:auto">Delete</button>
        </div>
      </div>`;
    })
    .join("");
  grid.querySelectorAll("[data-sname]").forEach((el) =>
    el.addEventListener("input", () => { usbCfg.scenes[+el.dataset.si].name = el.value; renderUsbCommands(); })
  );
  grid.querySelectorAll("[data-sk]").forEach((el) =>
    el.addEventListener("change", () => { usbCfg.scenes[+el.dataset.si].steps[+el.dataset.ki][el.dataset.sk] = Number(el.value); })
  );
  grid.querySelectorAll("[data-saddstep]").forEach((el) =>
    el.addEventListener("click", () => {
      const sc = usbCfg.scenes[+el.dataset.saddstep];
      sc.steps = sc.steps || [];
      if (sc.steps.length < MAX_SCENE_STEPS) sc.steps.push({ node_id: 1, pin: 4, op: 0, val: 0, dur: 200 });
      renderScenesView();
    })
  );
  grid.querySelectorAll("[data-sdelstep]").forEach((el) =>
    el.addEventListener("click", () => { usbCfg.scenes[+el.dataset.sdelstep].steps.splice(+el.dataset.ki, 1); renderScenesView(); })
  );
  grid.querySelectorAll("[data-srun]").forEach((el) =>
    el.addEventListener("click", () => {
      const sc = usbCfg.scenes[+el.dataset.srun];
      serialClient?.send({ cmd: "test_action", action: { type: "scene", value: sc.id } }).catch((e) => toast(e.message, false));
    })
  );
  grid.querySelectorAll("[data-sdel]").forEach((el) =>
    el.addEventListener("click", () => { usbCfg.scenes.splice(+el.dataset.sdel, 1); renderScenesView(); renderUsbCommands(); })
  );
}

$("btnSceneAdd")?.addEventListener("click", () => {
  if (!usbCfg) return;
  usbCfg.scenes = usbCfg.scenes || [];
  if (usbCfg.scenes.length >= MAX_SCENES) return toast(`Max ${MAX_SCENES} scenes`, false);
  const nextId = usbCfg.scenes.reduce((m, s) => Math.max(m, s.id || 0), 0) + 1;
  usbCfg.scenes.push({ id: nextId, name: `Scene ${nextId}`, steps: [{ node_id: 1, pin: 4, op: 0, val: 0, dur: 200 }] });
  renderScenesView();
  renderUsbCommands();
});

$("btnUsbExport")?.addEventListener("click", () => {
  if (!usbCfg) return;
  collectUsbForms();
  const blob = new Blob([JSON.stringify(usbCfg, null, 2)], { type: "application/json" });
  const a = document.createElement("a");
  a.href = URL.createObjectURL(blob);
  a.download = `offvoice-backup-${new Date().toISOString().slice(0, 10)}.json`;
  a.click();
  URL.revokeObjectURL(a.href);
  toast("Backup JSON downloaded!");
});
$("btnUsbImport")?.addEventListener("click", () => $("usbImportFile")?.click());
$("usbImportFile")?.addEventListener("change", async (e) => {
  const f = e.target.files?.[0];
  if (!f) return;
  try {
    const parsed = JSON.parse(await f.text());
    if (!Array.isArray(parsed.commands)) throw new Error("Invalid OffVoice backup file");
    usbCfg = parsed;
    usbCfg.nodes = usbCfg.nodes || [];
    usbCfg.scenes = usbCfg.scenes || [];
    fillUsbForms(usbCfg);
    renderNodesView();
    renderScenesView();
    toast("Backup loaded! Click Save All to apply to ESP32.");
  } catch (err) {
    toast("Import failed: " + err.message, false);
  }
  e.target.value = "";
});

$("btnNodeSave")?.addEventListener("click", () => {
  if (!usbCfg || !serialClient) return;
  collectUsbForms();
  serialBusy = true;
  setTimeout(() => { serialBusy = false; }, 2500);
  serialClient.send({ cmd: "set_config", data: usbCfg }).catch((e) => {
    serialBusy = false;
    toast("Save failed: " + e.message, false);
  });
});

// Wi-Fi Studio LAN launcher
$("btnOpenLan").addEventListener("click", () => {
  const ip = $("lanIpInput").value.trim();
  if (!ip) return;
  window.open(ip.startsWith("http") ? ip : `http://${ip}`, "_blank");
});
