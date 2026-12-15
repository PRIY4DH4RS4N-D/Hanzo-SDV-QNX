# VisionDrive for HANZO SDV (QNX SDP 8.0 / Raspberry Pi 4)

Modular C++17 edge-AI ADAS perception pipeline integrated with the **HANZO SDV** QNX Screen cockpit (`corex-cockpit` + `corex-service`).

## Implemented Features

1. **Object Detection (`src/detector.cpp`)**: Uses `dlopen` on `/usr/lib/libtensorflow-lite.so` with the pretrained, pre-quantized UINT8 **COCO SSD MobileNet v1** model (`detect.tflite`) for `person`, `bicycle`, `car`, `motorcycle`, `bus`, `truck`, `traffic_light`, and `stop_sign` (no training or quantization performed).
2. **SORT + ByteTrack Tracking (`src/tracker.cpp`)**: Constant-velocity Kalman prediction + two-stage ByteTrack IoU association (high-confidence `>= 0.45`, low-confidence `0.25..0.45`) for persistent track IDs and motion classification (`Approaching`, `Receding`, `Crossing`, `Stationary`).
3. **Lane, Road-Edge, Drivable-Area & Unknown Obstacle (`src/lane_detector.cpp`)**: Pure C++17 gradient + color-mask lane fitting with temporal smoothing, lane-departure detection, drivable-corridor consistency, and clustering of unmodeled road obstacles.
4. **Traffic Sign & Signal Awareness (`src/detector.cpp`, `src/adas_analyzer.cpp`)**: Combines COCO `stop_sign` / `traffic_light` detections with fast red/yellow regulatory & warning sign candidate detection.
5. **ADAS Safety & Relative-Motion Analysis (`src/adas_analyzer.cpp`)**: Uncalibrated monocular distance & TTC estimation, Forward Collision Warning (`FCW WARNING` / `FCW CRITICAL`), Pedestrian Proximity Warning (`PEDESTRIAN PROXIMITY`), Lane Departure Warning (`LANE DEPARTURE`), and Unknown Road Obstacle alerts.
6. **Annotated Video & Event Logs (`src/renderer.cpp`, `src/metrics.cpp`)**: Writes annotated MP4 (`<prefix>.mp4`), CSV (`<prefix>.csv`), JSONL (`<prefix>.jsonl`), and summary JSON (`<prefix>_summary.json`) with FPS, inference latency, process CPU%, and peak RAM (MB).
7. **Cockpit Integration (`include/visiondrive_telemetry.h`, `src/cockpit_pages.inc`)**: Atomically publishes a preview and telemetry. **Assist → Road footage** reads the separate recorded-road feed, and the simulated dashboard can still read its own feed.

## Environment Audit (Verified)

- **Windows SDK**: `C:\QNX\workspace` (`qnxsdp-env.bat`), QNX SDP 8.0 `qcc`/`q++ -Vgcc_ntoaarch64le` (GCC 12.2.0).
- **QNX Target Libraries**: `libscreen.so`, `libsocket.so`, `libm.so`, `libz.so`, `libjpeg.so`, `libpng16.so`, `libcam.so`.
- **Target Runtime Dependencies (on Pi 4)**: `ffmpeg` (for MP4 decode/encode) and `/usr/lib/libtensorflow-lite.so` (loaded dynamically via `dlopen`). Neither is bundled in the Windows QNX sysroot.
- **Pi 4 Wi-Fi SSH**: Replace `PI_ADDRESS` with the board address. The tested connection uses `-m hmac-sha2-256` (SSH) / `-o MACs=hmac-sha2-256` (SCP).

## Build from Windows PowerShell

```powershell
.\visiondrive\fetch-model.ps1
.\visiondrive\build-qnx.cmd
.\scripts\build-qnx.cmd
```

Or with CMake + QNX toolchain:

```powershell
cmd.exe /d /c "call C:\QNX\workspace\qnxsdp-env.bat && cmake -S visiondrive -B build\visiondrive-cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=visiondrive\cmake\qnx-aarch64.cmake && cmake --build build\visiondrive-cmake"
```

## Deploy to Raspberry Pi 4 over Wi-Fi

To try the recorded-road tab with actual dashcam footage, fetch Choi Kwang-mo's
3-minute Wonju drive under CC0.
[Source video and license](https://commons.wikimedia.org/wiki/File:2020-04-16_원주시_도로주행.webm)

```powershell
.\visiondrive\fetch-road.ps1
.\visiondrive\deploy.ps1 -Target 'qnxuser@PI_ADDRESS' -Video '.\build\visiondrive\wonju-road.mp4' -RemoteFolder 'visiondrive/real-road'
```

Run `sh "$HOME/visiondrive/real-road/run-road.sh"` on QNX. **Assist → Road footage**
shows the annotated recording at a target of 10 processed frames per second,
with a new pass after the end. **Dashboard** and **Assist → Driver assist**
show the existing simulated drive. Reports and the annotated first pass are in
`~/visiondrive/real-road/recorded-road/`. The source download script requires FFmpeg
with libx264 on Windows. Windows only prepares the video. The Pi decodes it,
runs the pretrained detector and tracks objects.

The December 15, 2026 Pi 4 validation processed 1,824 frames from the
182.4-second Wonju recording at 10.0 FPS in paced playback. Mean inference
latency was 75.4 ms and process peak RAM was 20.8 MB. The annotated MP4 was
182.4 seconds, and replay restarted after the first pass. The CSV and JSONL
contained 1,363 event rows. These are prototype event records and can
include repeated warnings for the same track.

For a synthetic smoke test:
```powershell
.\visiondrive\deploy.ps1 -Target 'qnxuser@PI_ADDRESS' -Video '.\build\visiondrive\synthetic-smoke.mp4'
```

## Run on Raspberry Pi 4 (QNX Terminal)

First verify `ffmpeg` and the TensorFlow Lite shared library on the Pi:

```sh
uname -a
command -v ffmpeg && ffmpeg -version
nm -D /usr/lib/libtensorflow-lite.so | grep TfLiteInterpreterInvoke
```

Then run VisionDrive + the HANZO SDV cockpit:

```sh
cd "$HOME/visiondrive"
export VISIONDRIVE_PREVIEW="$PWD/preview.rgb"
export VISIONDRIVE_TELEMETRY="$PWD/telemetry.bin"
./visiondrive /usr/lib/libtensorflow-lite.so detect.tflite road.mp4 run1 > benchmark.log 2>&1 &

cd "$HOME/visiondrive/cockpit"
sh run-cockpit.sh
```
