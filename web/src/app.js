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
  ["log_only", "Log Only"],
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
const SAFE_RELAY_PINS = [4, 5, 16, 17, 18, 21, 22, 23];
const SAFE_BTN_PINS = [13, 14, 19, 25];

function resizeNodeChannels(nd, targetCount) {
  normalizeNode(nd);
  const n = Math.max(1, Math.min(MAX_NODE_CH, Number(targetCount) || 1));
  if (nd.channels.length > n) {
    nd.channels.length = n;
  } else {
    while (nd.channels.length < n) {
      const used = new Set(nd.channels.flatMap((c) => [Number(c.pin), Number(c.btn_pin)]));
      const rPin = SAFE_RELAY_PINS.find((p) => !used.has(p)) ?? [2, 13, 14, 15, 19, 25, 38, 39].find((p) => !used.has(p)) ?? 2;
      const bPin = nd.channels.length < 4 ? (SAFE_BTN_PINS.find((p) => !used.has(p) && p !== rPin) ?? -1) : -1;
      nd.channels.push({ pin: rPin, btn_pin: bPin, label: `Relay ${nd.channels.length + 1}` });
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

const THEME_KEY = "vs_crt_theme";
const VALID_THEMES = ["green", "amber", "ice"];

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
  const t = VALID_THEMES.includes(theme) ? theme : "green";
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
  applyTheme(localStorage.getItem(THEME_KEY) || "green");
} catch (_) {
  applyTheme("green");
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
  ["btnUsbSave", "btnUsbMicTest", "btnUsbAddCmd", "btnUsbReload", "btnUsbReset", "btnUsbReboot", "btnUsbLedPower", "btnUsbLedApply"].forEach(
    (id) => ($(id).disabled = !connected)
  );
    if ($("btnUsbConnect")) {}
    if ($("btnNodeRefresh")) $("btnNodeRefresh").disabled = !connected;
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
      usbCfg.commands[+el.dataset.type].action.type = el.value;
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
  if (!Array.isArray(nd.channels) || !nd.channels.length) {
    nd.channels = [{ pin: nd.default_pin ?? 4, btn_pin: -1, label: "Light" }];
  }
  nd.default_pin = nd.channels[0].pin;
  return nd;
}

function checkNodeConflicts(nd) {
  const errors = [];
  const warnings = [];
  const used = new Map();
  const chErr = new Set();
  (nd.channels || []).forEach((ch, idx) => {
    const p = Number(ch.pin);
    const bp = Number(ch.btn_pin);
    if (isNaN(p) || p < 0 || p > 48) {
      errors.push(`CH${idx + 1}: Invalid output GPIO ${ch.pin}`);
      chErr.add(idx);
    } else if (p >= 26 && p <= 37) {
      errors.push(`CH${idx + 1}: GPIO ${p} reserved (Flash/PSRAM 26–37)`);
      chErr.add(idx);
    } else {
      if (p >= 34 && p <= 39) warnings.push(`CH${idx + 1}: GPIO ${p} is input-only on classic ESP32`);
      if (used.has(p)) {
        errors.push(`Conflict: GPIO ${p} used by ${used.get(p)} and CH${idx + 1} Relay`);
        chErr.add(idx);
      } else used.set(p, `CH${idx + 1} Relay`);
    }
    if (bp !== -1 && !isNaN(bp)) {
      if (bp < 0 || bp > 48) {
        errors.push(`CH${idx + 1}: Invalid button GPIO ${ch.btn_pin}`);
        chErr.add(idx);
      } else if (bp >= 26 && bp <= 37) {
        errors.push(`CH${idx + 1}: Button GPIO ${bp} reserved (26–37)`);
        chErr.add(idx);
      } else {
        if (bp === 0) warnings.push(`CH${idx + 1}: GPIO 0 is BOOT strapping pin`);
        if (used.has(bp)) {
          errors.push(`Conflict: GPIO ${bp} used by ${used.get(bp)} and CH${idx + 1} Button`);
          chErr.add(idx);
        } else used.set(bp, `CH${idx + 1} Button`);
      }
    }
  });
  return { errors, warnings, chErr };
}

function generateNodeIno(nd) {
  normalizeNode(nd);
  const hubMac = nodesStatus.hub_mac || "68:9D:D2:C3:48:C8";
  const ch = nodesStatus.channel || 1;
  const safeName = String(nd.name || `Node ${nd.id}`).replace(/"/g, "");
  const parts = /^([0-9A-Fa-f]{2}):([0-9A-Fa-f]{2}):([0-9A-Fa-f]{2}):([0-9A-Fa-f]{2}):([0-9A-Fa-f]{2}):([0-9A-Fa-f]{2})$/.exec(hubMac);
  const macBytes = parts ? parts.slice(1).map((x) => "0x" + x.toUpperCase()).join(", ") : "0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF";
  const chLines = nd.channels
    .map((c) => `  { ${Number(c.pin)}, ${Number(c.btn_pin ?? -1)}, "${String(c.label || "Relay").replace(/"/g, "")}", false, 0, HIGH, HIGH, 0 }`)
    .join(",\n");
  return `/*
 * OffVoice Multi-Channel ESP-NOW Node — ${safeName} (ID: ${nd.id})
 * Auto-generated by OffVoice Studio (Hub MAC: ${hubMac}, Channel: ${ch})
 * Channels: ${nd.channels.length} relay(s) + optional physical push button(s) (INPUT_PULLUP to GND)
 * Requires: ArduinoJson library (ESP32 / ESP32-C3 / ESP32-S3)
 */
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <ArduinoJson.h>

#define NODE_ID          ${nd.id}
#define NODE_NAME        "${safeName}"
#define DEFAULT_CHANNEL  ${ch}
#define RELAY_ACTIVE_LOW ${nd.active_low ? 1 : 0}
#define HEARTBEAT_MS     10000
#define DEBOUNCE_MS      50

const uint8_t HUB_MAC[6] = { ${macBytes} };

struct ChSlot {
  int pin;
  int btnPin;
  const char* label;
  bool state;
  unsigned long pulseOffAt;
  int lastBtnRead;
  int stableBtn;
  unsigned long lastDebounceMs;
};

static ChSlot g_ch[] = {
${chLines}
};
static const int CH_COUNT = sizeof(g_ch) / sizeof(g_ch[0]);
static unsigned long g_lastHb = 0;

static void writeRelay(ChSlot& s, bool on) {
  s.state = on;
  digitalWrite(s.pin, on ? (RELAY_ACTIVE_LOW ? LOW : HIGH) : (RELAY_ACTIVE_LOW ? HIGH : LOW));
}
static ChSlot* findByPin(int pin) {
  for (int i = 0; i < CH_COUNT; i++) if (g_ch[i].pin == pin) return &g_ch[i];
  return nullptr;
}
static void sendHeartbeat() {
  char msg[96];
  int n = snprintf(msg, sizeof(msg), "{\\"v\\":1,\\"hb\\":1,\\"id\\":%d,\\"name\\":\\"%s\\"}", NODE_ID, NODE_NAME);
  esp_now_send(HUB_MAC, (const uint8_t*)msg, n);
}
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
  if (!s) {
    // Allow controlling unlisted GPIO directly
    pinMode(pin, OUTPUT);
    if (!strcmp(op, "on")) digitalWrite(pin, RELAY_ACTIVE_LOW ? LOW : HIGH);
    else if (!strcmp(op, "off")) digitalWrite(pin, RELAY_ACTIVE_LOW ? HIGH : LOW);
    return;
  }
  if (!strcmp(op, "on")) { s->pulseOffAt = 0; writeRelay(*s, true); }
  else if (!strcmp(op, "off")) { s->pulseOffAt = 0; writeRelay(*s, false); }
  else if (!strcmp(op, "toggle")) { s->pulseOffAt = 0; writeRelay(*s, !s->state); }
  else if (!strcmp(op, "pulse")) { writeRelay(*s, true); s->pulseOffAt = millis() + constrain(dur, 20, 10000); }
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
  for (int i = 0; i < CH_COUNT; i++) {
    digitalWrite(g_ch[i].pin, RELAY_ACTIVE_LOW ? HIGH : LOW); // Prevent boot chatter
    pinMode(g_ch[i].pin, OUTPUT);
    if (g_ch[i].btnPin >= 0) pinMode(g_ch[i].btnPin, INPUT_PULLUP);
  }
  WiFi.mode(WIFI_STA); WiFi.disconnect();
  esp_wifi_set_channel(DEFAULT_CHANNEL, WIFI_SECOND_CHAN_NONE);
  Serial.printf("\\n=== OffVoice Node: %s (ID=%d, CH=%d, CHs=%d) ===\\nMAC: %s\\n", NODE_NAME, NODE_ID, DEFAULT_CHANNEL, CH_COUNT, WiFi.macAddress().c_str());
  if (esp_now_init() != ESP_OK) { Serial.println("esp_now_init failed"); return; }
  esp_now_register_recv_cb(onRecv);
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, HUB_MAC, 6);
  peer.channel = DEFAULT_CHANNEL; peer.encrypt = false;
  esp_now_add_peer(&peer);
  sendHeartbeat();
}
void loop() {
  unsigned long now = millis();
  if (now - g_lastHb >= HEARTBEAT_MS) { g_lastHb = now; sendHeartbeat(); }
  for (int i = 0; i < CH_COUNT; i++) {
    // Physical push button toggle (wire button between BTN_PIN and GND)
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
      g_ch[i].pulseOffAt = 0; writeRelay(g_ch[i], false);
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
    grid.innerHTML = `<div class="empty-state surface-card"><p>Connect your OffVoice hub in <b>Command Studio (USB Serial)</b> to create nodes, configure multi-channel relays + push buttons &amp; copy custom <code>.ino</code> sketches.</p></div>`;
    $("discoveredBox")?.classList.add("hidden");
    return;
  }

  const liveMap = new Map((nodesStatus.nodes || []).map((n) => [n.id, n]));
  const nodes = (usbCfg.nodes || []).map(normalizeNode);
  let anyConflict = false;

  if (!nodes.length) {
    grid.innerHTML = `<div class="empty-state surface-card"><p>No ESP-NOW nodes created yet. Click <b>+ Create Node</b> above to add your first wireless room node!</p></div>`;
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
        const chHtml = nd.channels
          .map(
            (c, ci) => `<div class="node-ch-row ${cf.chErr.has(ci) ? "has-err" : ""}">
              <div><label>CH${ci + 1} Label</label><input data-nidx="${i}" data-cidx="${ci}" data-ck="label" value="${esc(c.label || "")}" placeholder="Light" /></div>
              <div><label>Relay GPIO</label><input type="number" min="0" max="48" data-nidx="${i}" data-cidx="${ci}" data-ck="pin" value="${c.pin ?? 4}" /></div>
              <div><label>Btn (-1 off)</label><input type="number" min="-1" max="48" data-nidx="${i}" data-cidx="${ci}" data-ck="btn_pin" value="${c.btn_pin ?? -1}" /></div>
              <div class="node-ch-btns">
                <button class="btn success btn-xs" data-ntest="${i}" data-ctpin="${c.pin}" data-nop="1" title="Turn ON">ON</button>
                <button class="btn ghost btn-xs" data-ntest="${i}" data-ctpin="${c.pin}" data-nop="0" title="Turn OFF">OFF</button>
                <button class="btn ghost btn-xs" data-ntest="${i}" data-ctpin="${c.pin}" data-nop="2" title="Toggle">T</button>
                ${nd.channels.length > 1 ? `<button class="btn danger btn-xs" data-cdel="${i}" data-cidx="${ci}" title="Remove channel">&#x2715;</button>` : ""}
              </div>
            </div>`
          )
          .join("");
        return `<div class="node-card ${online ? "is-online" : ""}">
          <div class="node-head">
            <div class="node-title-row">
              <span class="node-dot ${online ? "online" : ""}"></span>
              <span class="node-id-badge mono">#${nd.id}</span>
              <strong style="font-size:14px">${esc(nd.name || "Node " + nd.id)}</strong>
            </div>
            <span class="node-status-pill mono ${online ? "online" : ""}">${esc(stText)}</span>
          </div>
          <div class="fields-grid">
            <div><label>Room / Node Name</label><input data-nidx="${i}" data-nk="name" value="${esc(nd.name || "")}" placeholder="e.g. Kitchen" /></div>
            <div><label>MAC (${esc(autoMac)})</label><input data-nidx="${i}" data-nk="mac" value="${esc(nd.mac || "")}" placeholder="AA:BB:CC:DD:EE:FF" /></div>
            <div><label>Relay Polarity</label><select data-nidx="${i}" data-nk="active_low"><option value="false" ${!nd.active_low ? "selected" : ""}>Active HIGH</option><option value="true" ${nd.active_low ? "selected" : ""}>Active LOW</option></select></div>
            <div><label>Channels (1–${MAX_NODE_CH})</label><select data-nch="${i}">${Array.from({ length: MAX_NODE_CH }, (_, k) => `<option value="${k + 1}" ${nd.channels.length === k + 1 ? "selected" : ""}>${k + 1} Relay${k === 0 ? "" : "s"}</option>`).join("")}</select></div>
          </div>
          <div class="node-ch-head">
            <span class="field-group-title mono" style="margin:0">RELAYS &amp; PUSH BUTTONS (${nd.channels.length}/${MAX_NODE_CH})</span>
            ${nd.channels.length < MAX_NODE_CH ? `<button class="btn ghost btn-xs" data-cadd="${i}">+ Add Relay</button>` : ""}
          </div>
          <div class="node-ch-list">${chHtml}</div>
          ${cf.errors.length ? `<div class="node-err mono">${cf.errors.map(esc).join("<br>")}</div>` : ""}
          ${cf.warnings.length ? `<div class="node-warn mono">${cf.warnings.map(esc).join(" · ")}</div>` : ""}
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
        else usbCfg.nodes[idx][k] = el.value;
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
    fillUsbForms(usbCfg);
    renderNodesView();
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
  }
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

$("btnNodeRefresh")?.addEventListener("click", () => {
  serialClient?.send({ cmd: "get_nodes" }).catch(() => {});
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
