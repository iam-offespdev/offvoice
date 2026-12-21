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
  echo "==> Building ESP32-S3 Voice Studio firmware..."
  idf.py -DSDKCONFIG_DEFAULTS=sdkconfig.defaults.esp32s3 build
fi

mkdir -p "$OUT_DIR"

cp "$FW_DIR/build/bootloader/bootloader.bin" "$OUT_DIR/bootloader.bin"
cp "$FW_DIR/build/partition_table/partition-table.bin" "$OUT_DIR/partition-table.bin"
cp "$FW_DIR/build/esp_voice_studio.bin" "$OUT_DIR/esp_voice_studio.bin"
cp "$FW_DIR/build/srmodels/srmodels.bin" "$OUT_DIR/srmodels.bin"

MODEL_OFFSET="$(python3 - <<'PY'
import csv
with open("build/partition_table/partition-table.bin", "rb") as f:
    data = f.read()
# Parse ESP32 partition table binary entries (32 bytes each)
for i in range(0, len(data), 32):
    entry = data[i:i+32]
    if entry[:2] != b"\xaa\x50":
        break
    offset = int.from_bytes(entry[4:8], "little")
    name = entry[12:28].split(b"\x00", 1)[0].decode("ascii", errors="ignore")
    if name == "model":
        print(f"0x{offset:x}")
        break
PY
)"

echo "==> Model partition offset: $MODEL_OFFSET"

echo "==> Generating merged single-file binary..."
python3 -m esptool --chip esp32s3 merge_bin \
  -o "$OUT_DIR/esp-voice-studio-merged.bin" \
  --flash_mode dio --flash_freq 80m --flash_size 16MB \
  0x0 "$OUT_DIR/bootloader.bin" \
  0x8000 "$OUT_DIR/partition-table.bin" \
  0x10000 "$OUT_DIR/esp_voice_studio.bin" \
  "$MODEL_OFFSET" "$OUT_DIR/srmodels.bin"

cat > "$OUT_DIR/manifest.json" <<EOF
{
  "builds": [
    {
      "id": "voicestudio-s3-hiesp",
      "name": "OffVoice S3 — Hi ESP",
      "tag": "RECOMMENDED",
      "chip": "ESP32-S3",
      "version": "1.0.0",
      "description": "100% offline speech recognition (WakeNet9 'Hi ESP' + MultiNet7 English with on-device G2P). Built-in Wi-Fi Web UI + USB Serial Studio. Default mic pins: BCLK=4, WS=5, DIN=6.",
      "parts": [
        { "path": "bootloader.bin", "offset": 0 },
        { "path": "partition-table.bin", "offset": 32768 },
        { "path": "esp_voice_studio.bin", "offset": 65536 },
        { "path": "srmodels.bin", "offset": $((MODEL_OFFSET)) }
      ],
      "merged": "esp-voice-studio-merged.bin"
    }
  ]
}
EOF

echo "==> Exported firmware bundle to $OUT_DIR"
ls -lh "$OUT_DIR"
