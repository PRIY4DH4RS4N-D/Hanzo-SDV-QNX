# QNX evaluation guide

[Walkthrough](../README.md) / [Target output](validation/pi-check.txt) / [Host output](validation/host.txt) / [Road metrics](validation/wonju/run_summary.json)

## What was built and checked

A clean Git worktree at `0f4af3a` supplied the source, headers, generated meshes, fonts, weather atlas and baked Blender frames. Both Windows build scripts completed against QNX SDP 8 with `-Vgcc_ntoaarch64le -O2 -Wall -Wextra -Werror`. The four [prebuilt programs](../prebuilt/qnx8-aarch64) are the outputs of this rebuild. They require the QNX ARM64 runtime. The hardware logs below came from the earlier deployed build. The rebuilt binaries have passed file and architecture checks, with a fresh on-board execution still pending.

| Question | Where to inspect | What the evidence establishes |
|---|---|---|
| How does the cockpit share state? | [Protocol](../include/corex.h), [client](../src/corex_ipc.c), [server](../src/corex_service.c) | Local synchronous message passing through the named service `sdv-corex` |
| How is a missed heartbeat handled? | [Model](../src/corex_model.c), [target output](validation/pi-check.txt) | Rear bit clears, the mask changes from 0x0F to 0x0B and speed settles at zero |
| What changes after an update? | [Bench transcript](validation/bench.txt) | The simulated target increases by 8 km/h. A failed subsequent patch returns to working slot B |
| Where does inference run? | [Detector](../visiondrive/src/detector.cpp), [pipeline](../visiondrive/src/main.cpp) | ARM64 process dynamically loads TensorFlow Lite and runs the quantized detector on the target |
| Can a reviewer reproduce the checks? | [Review utility](../scripts/review.py), [cockpit tests](../tests/cockpit_smoke.c), [perception tests](../visiondrive/tests/test_visiondrive.cpp) | Offline evidence inspection and separate host and target tests |

## Middleware and timing

1. The supervisor calls `name_attach`. Clients use `name_open` and send a versioned request with `MsgSend`. The server validates message length and protocol version, dispatches the operation, then calls `MsgReply` or `MsgError`. It handles disconnect pulses with `ConnectDetach`.
2. `TimerTimeout` bounds the send and reply wait to 120 ms. The supervisor arms the receive timeout against the next monotonic tick. The nominal 50 ms tick gives 20 updates per second. The 500 ms stale threshold spans ten nominal periods. These are configuration values. No worst-case execution time or deadline guarantee was measured.
3. One simulator publishes front, cabin, rear and power samples. A generation counter separates scenarios. The four zones are logical sources within that process. The cockpit and simulator communicate with the separate supervisor on the same Pi.
4. The perception process writes RGB previews and [binary telemetry](../include/visiondrive_telemetry.h). The cockpit reads these files independently of the supervisor IPC path. The connected road launcher also invokes FFmpeg for decoding and encoding.

## Numerical checks

| Test | Observed output | Interpretation |
|---|---|---|
| Normal cruise | state 1, 0x0F, 66 km/h | All zones online |
| Obstacle | state 2, 0x0F, 0 km/h | Simulated brake response |
| Rear heartbeat loss | state 3, 0x0B, 0 km/h | Fault stop |
| Hot pack | state 4, 0x0F, 28 km/h | Thermal scenario limit |
| Recovery | state 1, 0x0F, 66 km/h | Cruise resumes |
| Adaptive cruise | 38 km/h | Follow target reached |
| Gear request | Reverse rejected | Interlock active while moving |
| Sport | 92 km/h | Configured speed reached |

The [additional bench sequence](validation/bench.txt) includes a different thermal experiment. Injecting drift of 18 degrees capped the speed at 40 km/h. Slot flags 1, 3 and 5 indicate B active, B with a pending failure, then B with recovery recorded. The implementation schedules recovery after 60 ticks, nominally three seconds. It changes in-memory state. No firmware flash, signed OTA delivery or partition swap occurs.

## Perception measurement boundaries

The full benchmark used a prerecorded 182.4 s drive. At 10 samples per second the expected count is 1,824. The measured 182.317 s wall interval gives 10.0045 FPS. The detector call averaged 75.3787 ms, about 75.4% of a nominal 100 ms frame interval. This average excludes separate tracking, lane, drawing and encoding stages. It cannot establish tail latency.

The [metrics implementation](../visiondrive/src/metrics.cpp) reports process CPU time divided by wall time. 195.412% is about 1.95 CPU cores averaged over the interval. The 20.8086 MB memory field uses process resource usage with an address-space fallback. Neither figure covers the complete cockpit and FFmpeg process tree. The 1,363 warnings are frame-level records. There is no labeled accuracy evaluation.

The [complete benchmark](validation/wonju/) and the shorter judged walkthrough are separate sessions. The walkthrough was stopped before a full video pass finished. Do not infer a clean benchmark exit from the walkthrough. Recorded footage can show false positives and incorrect lane crossings.

## Reproduction

Run `python scripts/review.py` with Python 3.9+ on Windows, Linux or macOS. It needs no network, compiler or Python packages. It checks SHA-256 hashes for media and binaries, ELF headers, recorded bench transitions, throughput arithmetic and paired CSV/JSONL events. This is an offline check of existing evidence.

Run `python scripts/review.py --stage` to assemble a simulator directory. Use `--road path/to/road.mp4` to include perception, or add `--rebuilt` after building locally. The road option expects the original model at `build/visiondrive/model/detect.tflite` or the path given by `--model`. The classifier is a standalone experiment outside the main pipeline. Use a new destination on the Pi for each installation.

For an independent single pass, enter the staged target directory and run the following with no other cockpit benchmark active.

```sh
chmod +x visiondrive
mkdir -p results
./visiondrive /usr/lib/libtensorflow-lite.so detect.tflite road.mp4 results/road --max-sec 183 --fps 10 --threads 3 --pace
cat results/road_summary.json
```

For the Windows cockpit regression test, use a GNU C compiler and run from the repository root after staging.

```powershell
$env:HANZO_STUDIO=(Resolve-Path assets/studio/hanzo-hd.rgb).Path
$env:HANZO_ROAD_COUPE=(Resolve-Path assets/studio/road-coupe.rgba).Path
gcc -std=c11 -Iinclude tests/cockpit_smoke.c src/cockpit_suite.c src/cockpit_draw.c src/corex_model.c -lm -o build/check.exe
.\build\check.exe
```
