#!/bin/bash
# Packages a Beeb Miner firmware release for the shbeebpool.com web flasher.
#
#   . ~/esp-idf-v5.5.3/export.sh && idf.py build && beeb-release/package.sh <out-dir>
#
# For each board config (config-beeb-<board>.cvs, no WiFi or address in it:
# miners are set up afterwards on their own /beebsetup page) this writes the
# factory settings image and a manifest-<board>.json listing every image, its
# flash offset and SHA-256. Images shared by all boards are written once.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(dirname "$here")"
out="${1:?usage: package.sh <out-dir>}"
mkdir -p "$out"
b="$root/build"
ver="$(python3 -c "import json;print(json.load(open('$b/project_description.json'))['project_version'])")"

cp "$b/bootloader/bootloader.bin" "$out/bootloader.bin"
cp "$b/partition_table/partition-table.bin" "$out/partition-table.bin"
cp "$b/esp-miner.bin" "$out/esp-miner.bin"
cp "$b/ota_data_initial.bin" "$out/ota_data_initial.bin"

sha() { shasum -a 256 "$1" | cut -d' ' -f1; }
for cfg in "$here"/config-beeb-*.cvs; do
  board="${cfg##*config-beeb-}"; board="${board%.cvs}"
  python "$IDF_PATH/components/nvs_flash/nvs_partition_generator/nvs_partition_gen.py" generate "$cfg" "$out/config-$board.bin" 0x6000 >/dev/null
  model="$(grep '^devicemodel,' "$cfg" | cut -d, -f4)"
  cat > "$out/manifest-$board.json" <<EOF
{
  "version": "$ver",
  "board": "Bitaxe $model $board",
  "chip": "esp32s3",
  "parts": [
    { "name": "bootloader", "offset": "0x0", "path": "bootloader.bin", "sha256": "$(sha "$out/bootloader.bin")", "trim": true },
    { "name": "partition table", "offset": "0x8000", "path": "partition-table.bin", "sha256": "$(sha "$out/partition-table.bin")" },
    { "name": "factory settings", "offset": "0x9000", "path": "config-$board.bin", "sha256": "$(sha "$out/config-$board.bin")", "settings": true },
    { "name": "miner firmware", "offset": "0x10000", "path": "esp-miner.bin", "sha256": "$(sha "$out/esp-miner.bin")", "trim": true },
    { "name": "boot selector", "offset": "0xf10000", "path": "ota_data_initial.bin", "sha256": "$(sha "$out/ota_data_initial.bin")" }
  ]
}
EOF
  echo "packaged $board ($model) $ver"
done
