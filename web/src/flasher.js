// Direct USB flashing using Web Serial API + esptool-js
// Works with local vendor bundle (./vendor/esptool-js.js) or falls back to unpkg ESM CDN.

async function loadEsptool() {
  const candidates = [
    "../vendor/esptool-js.js",
    "https://unpkg.com/esptool-js@0.4.5/bundle.js",
    "https://cdn.jsdelivr.net/npm/esptool-js@0.4.5/bundle.js",
  ];
  let lastErr;
  for (const url of candidates) {
    try {
      const mod = await import(url);
      if (mod.ESPLoader && mod.Transport) return mod;
    } catch (e) {
      lastErr = e;
    }
  }
  throw new Error("Could not load esptool-js (check internet or vendor bundle). " + (lastErr?.message || ""));
}

async function fetchBinaryString(url) {
  const sep = url.includes("?") ? "&" : "?";
  const res = await fetch(url + sep + "t=" + Date.now(), { cache: "no-store" });
  if (!res.ok) throw new Error(`Failed to fetch ${url} (HTTP ${res.status})`);
  const bytes = new Uint8Array(await res.arrayBuffer());
  let str = "";
  const chunk = 0x8000;
  for (let i = 0; i < bytes.length; i += chunk) {
    str += String.fromCharCode.apply(null, bytes.subarray(i, i + chunk));
  }
  return str;
}

export async function flashParts({ parts, baudrate = 921600, eraseAll = false, onLog, onProgress }) {
  if (!("serial" in navigator)) {
    throw new Error("Web Serial API not supported. Please use Google Chrome or Microsoft Edge on desktop.");
  }
  onLog("Loading esptool-js...");
  const { ESPLoader, Transport } = await loadEsptool();

  onLog("Select your ESP32-S3 USB port in the browser dialog...");
  const port = await navigator.serial.requestPort();
  const transport = new Transport(port, true);

  const terminal = {
    clean: () => {},
    writeLine: (data) => onLog(data),
    write: (data) => {
      if (data && data.trim()) onLog(data.replace(/\r/g, ""));
    },
  };

  try {
    onProgress("Connecting to ESP32-S3 bootloader...", 5);
    const loader = new ESPLoader({
      transport,
      baudrate: Number(baudrate),
      terminal,
    });
    const chip = await loader.main();
    onLog(`Connected to: ${chip}`);
    if (Number(baudrate) > 115200) {
      onLog("Tip: If baudrate change times out on native USB (0x303a:0x1001), switch selector to 115200 baud.");
    }

    onProgress("Downloading firmware images...", 12);
    const fileArray = [];
    for (const part of parts) {
      let data;
      if (part.dataStr) {
        data = part.dataStr;
      } else {
        onLog(`Fetching ${part.label || part.url} -> ${part.offsetHex}`);
        data = await fetchBinaryString(part.url);
      }
      fileArray.push({ data, address: part.offset });
    }

    onProgress("Flashing firmware over USB...", 20);
    await loader.writeFlash({
      fileArray,
      flashSize: "keep",
      flashMode: "keep",
      flashFreq: "keep",
      eraseAll,
      compress: true,
      reportProgress: (fileIndex, written, total) => {
        const fileFrac = total > 0 ? written / total : 0;
        const overall = 20 + Math.round(((fileIndex + fileFrac) / fileArray.length) * 78);
        onProgress(`Flashing part ${fileIndex + 1}/${fileArray.length} (${Math.round(fileFrac * 100)}%)`, overall);
      },
    });

    onProgress("Resetting ESP32-S3...", 99);
    if (typeof loader.after === "function") {
      await loader.after("hard_reset");
    } else if (typeof loader.hardReset === "function") {
      await loader.hardReset();
    } else {
      await transport.setDTR(false);
      await transport.setRTS(true);
      await new Promise((r) => setTimeout(r, 120));
      await transport.setRTS(false);
    }
    onProgress("Flash complete!", 100);
    onLog("Done! ESP32-S3 is rebooting into OffVoice.");
  } finally {
    try {
      await transport.disconnect();
    } catch (_) {}
    try {
      if (port && (port.readable || port.writable)) {
        await port.close();
      }
    } catch (_) {}
  }
}

export async function fileToBinaryString(file) {
  const bytes = new Uint8Array(await file.arrayBuffer());
  let str = "";
  const chunk = 0x8000;
  for (let i = 0; i < bytes.length; i += chunk) {
    str += String.fromCharCode.apply(null, bytes.subarray(i, i + chunk));
  }
  return str;
}
