#!/bin/sh
set -eu
base=$(CDPATH= cd "$(dirname "$0")" && pwd)
cd "$base"
export HANZO_STUDIO="$base/hanzo-hd.rgb"
export HANZO_ROAD_COUPE="$base/road-coupe.rgba"
input=${1:-road.mp4}
model=${VISIONDRIVE_MODEL:-detect.tflite}
runtime=${VISIONDRIVE_TFLITE:-/usr/lib/libtensorflow-lite.so}
for file in "$input" "$model" "$runtime"; do
    if [ ! -r "$file" ]; then
        printf 'VisionDrive cannot read %s\n' "$file" >&2
        exit 1
    fi
done
mkdir -p recorded-road
VISIONDRIVE_ROAD_PREVIEW="$base/recorded-road/preview.rgb"
VISIONDRIVE_ROAD_TELEMETRY="$base/recorded-road/telemetry.bin"
export VISIONDRIVE_ROAD_PREVIEW VISIONDRIVE_ROAD_TELEMETRY
VISIONDRIVE_PREVIEW="$VISIONDRIVE_ROAD_PREVIEW" VISIONDRIVE_TELEMETRY="$VISIONDRIVE_ROAD_TELEMETRY" \
    ./visiondrive "$runtime" "$model" "$input" recorded-road/run --max-sec 183 --fps 10 --threads 3 --pace --loop \
    > recorded-road/perception.log 2>&1 &
perception=$!
trap 'kill "$perception" 2>/dev/null || :; wait "$perception" 2>/dev/null || :' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
sh cockpit/run-cockpit.sh --visiondrive
