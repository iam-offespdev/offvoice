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
  echo "==> Building ESP32-S3 OffVoice firmware (with dual-slot OTA)..."
  idf.py -DSDKCONFIG_DEFAULTS=sdkconfig.defaults.esp32s3 build
fi

mkdir -p "$OUT_DIR"

cp "$FW_DIR/build/bootloader/bootloader.bin" "$OUT_DIR/bootloader.bin"
cp "$FW_DIR/build/partition_table/partition-table.bin" "$OUT_DIR/partition-table.bin"
cp "$FW_DIR/build/esp_voice_studio.bin" "$OUT_DIR/esp_voice_studio.bin"
cp "$FW_DIR/build/srmodels/srmodels.bin" "$OUT_DIR/srmodels.bin"

HAS_OTADATA=0
if [ -f "$FW_DIR/build/ota_data_initial.bin" ]; then
  cp "$FW_DIR/build/ota_data_initial.bin" "$OUT_DIR/ota_data_initial.bin"
  HAS_OTADATA=1
fi

read -r OTADATA_OFFSET APP_OFFSET MODEL_OFFSET < <(python3 - <<'PY'
with open("build/partition_table/partition-table.bin", "rb") as f:
    data = f.read()
otadata_off = ""
app_off = ""
model_off = ""
for i in range(0, len(data), 32):
    entry = data[i:i+32]
    if entry[:2] != b"\xaa\x50":
        break
    offset = int.from_bytes(entry[4:8], "little")
    name = entry[12:28].split(b"\x00", 1)[0].decode("ascii", errors="ignore")
    if name == "otadata":
        otadata_off = f"0x{offset:x}"
    elif name in ("ota_0", "factory") and not app_off:
        app_off = f"0x{offset:x}"
    elif name == "model":
        model_off = f"0x{offset:x}"
print(otadata_off or "none", app_off or "0x10000", model_off or "0x290000")
PY
)

echo "==> Offsets: otadata=$OTADATA_OFFSET app=$APP_OFFSET model=$MODEL_OFFSET"

echo "==> Generating merged single-file binary..."
MERGE_ARGS=(
  0x0 "$OUT_DIR/bootloader.bin"
  0x8000 "$OUT_DIR/partition-table.bin"
)
if [ "$HAS_OTADATA" -eq 1 ] && [ "$OTADATA_OFFSET" != "none" ]; then
  MERGE_ARGS+=("$OTADATA_OFFSET" "$OUT_DIR/ota_data_initial.bin")
fi
MERGE_ARGS+=(
  "$APP_OFFSET" "$OUT_DIR/esp_voice_studio.bin"
  "$MODEL_OFFSET" "$OUT_DIR/srmodels.bin"
)

python3 -m esptool --chip esp32s3 merge_bin \
  -o "$OUT_DIR/esp-voice-studio-merged.bin" \
  --flash_mode dio --flash_freq 80m --flash_size 16MB \
  "${MERGE_ARGS[@]}"

if [ "$HAS_OTADATA" -eq 1 ] && [ "$OTADATA_OFFSET" != "none" ]; then
  OTADATA_JSON="        { \"path\": \"ota_data_initial.bin\", \"offset\": $((OTADATA_OFFSET)) },"
else
  OTADATA_JSON=""
fi

cat > "$OUT_DIR/manifest.json" <<EOF
{
  "builds": [
    {
      "id": "voicestudio-s3-hiesp",
      "name": "OffVoice S3 — Hi ESP (OTA Ready)",
      "tag": "RECOMMENDED",
      "chip": "ESP32-S3",
      "version": "1.0.0",
      "description": "100% offline speech recognition (WakeNet9 'Hi ESP' + MultiNet7 English) + 17 WLED effects + INMP441 music sync + Dual-Slot Wi-Fi OTA updates. Default mic pins: BCLK=4, WS=5, DIN=6.",
      "parts": [
        { "path": "bootloader.bin", "offset": 0 },
        { "path": "partition-table.bin", "offset": 32768 },
${OTADATA_JSON}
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
