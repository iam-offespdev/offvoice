// Web Serial JSON bridge client for ESP Voice Studio firmware
// Protocol prefix: "@@VS@@" followed by JSON line

export class VoiceStudioSerial {
  constructor({ onMessage, onLog, onClose }) {
    this.port = null;
    this.reader = null;
    this.writer = null;
    this.onMessage = onMessage || (() => {});
    this.onLog = onLog || (() => {});
    this.onClose = onClose || (() => {});
    this._running = false;
    this._sendChain = Promise.resolve();
    this._encoder = new TextEncoder();
  }

  async connect(baudRate = 115200) {
    if (!("serial" in navigator)) {
      throw new Error("Web Serial API requires Chrome or Edge on desktop.");
    }
    this.port = await navigator.serial.requestPort();
    await this.port.open({ baudRate });
    this._running = true;
    this.writer = this.port.writable.getWriter();
    this._readLoop();
  }

  async _readLoop() {
    const decoder = new TextDecoderStream();
    const readableClosed = this.port.readable.pipeTo(decoder.writable).catch(() => {});
    this.reader = decoder.readable.getReader();
    let buffer = "";

    try {
      while (this._running) {
        const { value, done } = await this.reader.read();
        if (done) break;
        buffer += value;
        const lines = buffer.split(/\r?\n/);
        buffer = lines.pop() || "";
        for (const line of lines) {
          if (!line) continue;
          const idx = line.indexOf("@@VS@@");
          if (idx >= 0) {
            const payload = line.slice(idx + 6).trim();
            try {
              const msg = JSON.parse(payload);
              this.onMessage(msg);
              continue;
            } catch (_) {}
          }
          this.onLog(line);
        }
      }
    } catch (e) {
      if (this._running) this.onLog("Serial read ended: " + e.message);
    } finally {
      try { this.reader?.releaseLock(); } catch (_) {}
      await readableClosed;
      this.onClose();
    }
  }

  send(obj) {
    if (!this.writer || !this._running) {
      return Promise.reject(new Error("Not connected"));
    }
    const line = JSON.stringify(obj) + "\n";
    const task = this._sendChain.then(async () => {
      if (!this.writer || !this._running) return;
      await this.writer.write(this._encoder.encode(line));
    });
    // Keep chain healthy even if one write fails
    this._sendChain = task.catch(() => {});
    return task;
  }

  async disconnect() {
    this._running = false;
    try { await this._sendChain; } catch (_) {}
    try { await this.reader?.cancel(); } catch (_) {}
    try { this.writer?.releaseLock(); } catch (_) {}
    try { await this.port?.close(); } catch (_) {}
    this.port = null;
    this.reader = null;
    this.writer = null;
  }
}
