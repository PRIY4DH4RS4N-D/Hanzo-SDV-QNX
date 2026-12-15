#!/bin/sh
set -eu
cd "$(dirname "$0")"
export HANZO_STUDIO="$PWD/hanzo-hd.rgb"
export HANZO_ROAD_COUPE="$PWD/road-coupe.rgba"
chmod +x cockpit/corex-service cockpit/corex-cockpit
case "${1:-drive}" in
  drive) exec sh cockpit/run-cockpit.sh ;;
  test) exec sh cockpit/run-cockpit.sh --test ;;
  road)
    command -v ffmpeg >/dev/null || { echo "Missing target ffmpeg"; exit 1; }
    chmod +x visiondrive
    exec sh run-road.sh ;;
  *) echo "Usage: sh start.sh [drive|test|road]"; exit 2 ;;
esac
