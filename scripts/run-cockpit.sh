#!/bin/sh
set -eu

base=$(CDPATH= cd "$(dirname "$0")" && pwd)
export HANZO_STUDIO="${HANZO_STUDIO:-$base/hanzo-hd.rgb}"
export HANZO_ROAD_COUPE="${HANZO_ROAD_COUPE:-$base/road-coupe.rgba}"

if [ "${1:-}" = "--install" ]; then
    destination="$HOME/HANZO-SDV"
    mkdir -p "$destination"
    if [ "$base" != "$destination" ]; then
        for file in corex-service corex-cockpit run-cockpit.sh hanzo-hd.rgb flank.rgb tail.rgb road-coupe.rgba; do
            cp "$base/$file" "$destination/.$file.new"
            chmod 755 "$destination/.$file.new"
            mv -f "$destination/.$file.new" "$destination/$file"
        done
        if [ -f "$base/Barlow-OFL.txt" ]; then
            cp "$base/Barlow-OFL.txt" "$destination/Barlow-OFL.txt"
        fi
    fi
    printf 'Installed in %s\nRun: sh "$HOME/HANZO-SDV/run-cockpit.sh"\n' "$destination"
    exit 0
fi

mode=${1:-run}
case "$mode" in
    run|--test|--tour|--visiondrive) ;;
    *) printf 'Usage: %s [--install|--test|--tour|--visiondrive]\n' "$0" >&2; exit 2 ;;
esac

supervisor_pid=
simulator_pid=
cleanup() {
    for process in "$simulator_pid" "$supervisor_pid"; do
        if [ -n "$process" ]; then
            kill "$process" 2>/dev/null || :
            wait "$process" 2>/dev/null || :
        fi
    done
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

log="$base/supervisor.log"
"$base/corex-service" supervise >>"$log" 2>&1 &
supervisor_pid=$!
"$base/corex-service" wait > /dev/null || {
    printf 'HANZO SDV supervisor unavailable. See %s\n' "$log" >&2
    exit 1
}
if ! kill -0 "$supervisor_pid" 2>/dev/null; then
    printf 'Another HANZO SDV supervisor may already be running. See %s\n' "$log" >&2
    exit 1
fi

"$base/corex-service" simulate >>"$base/simulator.log" 2>&1 &
simulator_pid=$!
if [ "$mode" = "--test" ]; then
    "$base/corex-service" test
elif [ "$mode" = "--tour" ] || [ "$mode" = "--visiondrive" ]; then
    "$base/corex-cockpit" "$mode"
else
    "$base/corex-cockpit"
fi
