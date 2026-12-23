#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
FW_DIR="$ROOT_DIR/firmware"
OUT_DIR="$ROOT_DIR/web/firmware"
IDF_EXPORT="${IDF_EXPORT:-/home/abhishek/esp-idf-v5.3.1/export.sh}"

echo "==> Sourcing ESP-IDF from $IDF_EXPORT"
# shellcheck disable=SC1090
source "$IDF_EXPORT" >/dev/null 2>&1

cd "$FW_DIR"
export IDF_COMPONENT_MANAGER=0

if [ ! -f "$FW_DIR/build/esp_voice_studio.bin" ] || [ "${1:-}" = "--rebuild" ]; then
  echo "==> Building ESP32-S3 OffVoice firmware (Alexa + 80 commands)..."
  idf.py -DSDKCONFIG_DEFAULTS=sdkconfig.defaults.esp32s3 build
fi

mkdir -p "$OUT_DIR"
rm -f "$OUT_DIR/ota_data_initial.bin"

cp "$FW_DIR/build/bootloader/bootloader.bin" "$OUT_DIR/bootloader.bin"
cp "$FW_DIR/build/partition_table/partition-table.bin" "$OUT_DIR/partition-table.bin"
cp "$FW_DIR/build/esp_voice_studio.bin" "$OUT_DIR/esp_voice_studio.bin"
cp "$FW_DIR/build/srmodels/srmodels.bin" "$OUT_DIR/srmodels.bin"

read -r APP_OFFSET MODEL_OFFSET < <(python3 - <<'PY'
with open("build/partition_table/partition-table.bin", "rb") as f:
    data = f.read()
app_off = ""
model_off = ""
for i in range(0, len(data), 32):
    entry = data[i:i+32]
    if entry[:2] != b"\xaa\x50":
        break
    offset = int.from_bytes(entry[4:8], "little")
    name = entry[12:28].split(b"\x00", 1)[0].decode("ascii", errors="ignore")
    if name == "factory":
        app_off = f"0x{offset:x}"
    elif name == "model":
        model_off = f"0x{offset:x}"
print(app_off or "0x20000", model_off or "0x320000")
PY
)

echo "==> Offsets: app=$APP_OFFSET model=$MODEL_OFFSET"

echo "==> Generating merged single-file binary..."
python3 -m esptool --chip esp32s3 merge_bin \
  -o "$OUT_DIR/esp-voice-studio-merged.bin" \
  --flash_mode dio --flash_freq 80m --flash_size 16MB \
  0x0 "$OUT_DIR/bootloader.bin" \
  0x8000 "$OUT_DIR/partition-table.bin" \
  "$APP_OFFSET" "$OUT_DIR/esp_voice_studio.bin" \
  "$MODEL_OFFSET" "$OUT_DIR/srmodels.bin"

cat > "$OUT_DIR/manifest.json" <<EOF
{
  "builds": [
    {
      "id": "voicestudio-s3-alexa",
      "name": "OffVoice S3 — Alexa (80 Commands)",
      "tag": "RECOMMENDED",
      "chip": "ESP32-S3",
      "version": "1.0.0",
      "description": "100% offline speech recognition (WakeNet9 'Alexa' + MultiNet7 English, up to 80 commands) + DC-blocker filter + 17 WLED effects + INMP441 music sync. Default mic pins: BCLK=4, WS=5, DIN=6.",
      "parts": [
        { "path": "bootloader.bin", "offset": 0 },
        { "path": "partition-table.bin", "offset": 32768 },
        { "path": "esp_voice_studio.bin", "offset": $((APP_OFFSET)) },
        { "path": "srmodels.bin", "offset": $((MODEL_OFFSET)) }
      ],
      "merged": "esp-voice-studio-merged.bin"
    }
  ]
}
EOF

echo "==> Exported firmware bundle to $OUT_DIR"
ls -lh "$OUT_DIR"
