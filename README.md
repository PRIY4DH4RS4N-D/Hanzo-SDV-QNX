![HANZO SDV on QNX 8](docs/media/hanzo.svg)

# HANZO SDV

[![MIT License](https://img.shields.io/badge/License-MIT-b91c36.svg)](LICENSE)

**[Download the 2:54 hackathon demo](https://github.com/PRIY4DH4RS4N-D/Hanzo-SDV-QNX/raw/refs/heads/main/docs/media/HANZO-SDV-QNX.mp4)** · [English captions](docs/media/HANZO-SDV-QNX.srt) · [30-second terminal replay](docs/media/HANZO-SDV-Terminal-30s.mp4) · [Results](#validation) · [Build](#build-and-run)

What happens when a vehicle update fails while the cockpit is running? HANZO lets you install a simulated performance update, inject a faulty patch and watch the QNX supervisor restore the last working limits. A separate C++ process runs object detection on recorded road video on the same Raspberry Pi 4.

[![Live QNX cockpit showing the highway simulation](docs/media/dashboard.jpg)](docs/media/HANZO-SDV-QNX.mp4)

## QNX results at a glance

**[Engineering evaluation](docs/evaluation.md)** ? [Raw QNX checks](docs/validation/pi-check.txt) ? [Clean build tests](docs/validation/host.txt) ? [ARM64 programs](prebuilt/qnx8-aarch64) ? [File hashes](docs/validation/sha256.txt)

| Layer | Result | Evaluation boundary |
|---|---|---|
| QNX services | 8 of 8 scenario and drive checks passed on Pi 4B | 50 ms configured supervisor tick, four logical zones, 500 ms stale threshold |
| Fault handling | Losing the rear zone cleared bit 2 and speed reached 0 km/h | Simulator injected the fault. Recovery restored all four zones and 66 km/h |
| Runtime updates | 66 to 74 km/h, then recovery to 74 km/h | In-memory package and failed update simulation |
| On-device AI | 1,824 frames in 182.317 s, mean detector call 75.38 ms | Paced replay at 10 FPS. CPU usage averaged about 1.95 cores for the perception process |
| Host regression | 20 layouts, 136 index destinations and 3 perception tests passed | Host tests are separate from QNX hardware results |

<details>
<summary><b>Review without QNX or prepare a Pi installation</b></summary>

A complete clone includes the source, generated headers, Blender assets, validation results and four prebuilt QNX programs. Run these commands from the repository root with Python 3.9 or newer.

```sh
python scripts/review.py
python scripts/review.py --stage
```

The first command checks recorded evidence. The second assembles the simulator in `build/hanzo-pi`. For recorded perception, run the [model](visiondrive/fetch-model.ps1) and [road](visiondrive/fetch-road.ps1) download scripts first, then use `python scripts/review.py --road build/visiondrive/wonju-road.mp4` instead of the simulator-only staging command.

Copy the staged folder to a new directory on your QNX 8 ARM64 Pi. Substitute its actual address.

```sh
scp -r build/hanzo-pi qnxuser@PI_ADDRESS:~/hanzo-review
ssh qnxuser@PI_ADDRESS
cd ~/hanzo-review
sh start.sh test
sh start.sh drive
```

Exit the drive view before using `sh start.sh road` with the perception bundle. The Pi needs QNX Screen, and the road path additionally requires target FFmpeg and TensorFlow Lite. The proprietary OS, SDK, pretrained model and source video remain external. The rebuild and staging checks passed on Windows. These new binaries still need an independent Pi run.

</details>

## Demo guide

| Time | What to watch | Evidence |
|---|---|---|
| 00:00 | QNX terminal launch, Blender reveal and highway simulation | [Coupe](docs/media/coupe.jpg) |
| 00:31 | VisionDrive switches to recorded video. Full-screen detection starts at 00:36 and runs for about 21 seconds. | [Metrics](docs/media/vision.jpg) · [Detection](docs/media/detection.jpg) |
| 01:00 | Slot B changes the target from 66 to 74 km/h. A bad patch triggers recovery. | [Rollback](docs/media/rollback.jpg) |
| 01:12 | Driver profiles, simulated body outputs, thermal stress and V2X isolation | [Zones](docs/media/zones.jpg) · [Twin](docs/media/twin.jpg) · [V2X](docs/media/v2x.jpg) |
| 01:44 | Rear zone timeout, telemetry, diagnostics and driver assistance | [Telemetry](docs/media/telemetry.jpg) |
| 02:08 | Vehicle inspection, parking hold and recovery, navigation and controls | [Studio](docs/media/studio.jpg) · [Valet](docs/media/valet.jpg) |

<details open>
<summary><b>Explore the cockpit captures</b></summary>

| On-device perception | Software recovery |
|---|---|
| ![Recorded road and inference metrics](docs/media/vision.jpg) | ![Restored limits](docs/media/rollback.jpg) |
| **Thermal stress** | **Valet obstacle hold** |
| ![Digital twin](docs/media/twin.jpg) | ![Simulated parking](docs/media/valet.jpg) |

These frames come from the Pi recording. The walkthrough automates terminal entry and tab changes. The short video replays formatted [bench results](docs/validation/bench.txt).

</details>

## Architecture

```mermaid
flowchart LR
  Z[Four simulated zones] -->|QNX messages| S[50 ms supervisor]
  S <-->|Commands and status| C[QNX Screen cockpit]
  V[Road MP4] --> F[FFmpeg on Pi]
  F --> M[Quantized SSD MobileNet]
  F --> L[Lane and obstacle heuristics]
  M --> T[Tracking and alerts]
  L --> T
  T -->|RGB preview and telemetry| C
  T --> R[MP4 and event reports]
```

The [C supervisor](src/corex_service.c) monitors front, cabin, rear and power heartbeats. The [vehicle model](src/corex_model.c) sets speed limits and handles recovery. [QNX Screen](src/cockpit_qnx.c) renders the cockpit. [VisionDrive](visiondrive/src/main.cpp) processes prerecorded frames on ARM64 independently of the simulated drive.

**Scope.** The QNX processes, message passing and inference run on the Pi. Actuators, update slots, network threats, driver monitoring and valet parking are simulations. No physical vehicle or live camera is required. Lane lines can cross incorrectly and alerts can repeat. This demonstration has no vehicle safety certification.

## Validation

| Check | Recorded result | Source |
|---|---|---|
| Raspberry Pi 4B | QNX 8.0.0, FFmpeg 8.0, TensorFlow Lite | [Target output and SHA-256 hashes](docs/validation/pi-check.txt) |
| Supervisor | 8 passes including obstacle stop, rear timeout, thermal limit and reverse interlock | [QNX test output](docs/validation/pi-check.txt) |
| Recorded road benchmark | 1,824 frames, 10.0045 FPS paced, 75.38 ms mean inference, 20.81 MB reported peak RAM | [Summary JSON](docs/validation/wonju/run_summary.json) |
| Perception reports | 1,363 event records | [CSV](docs/validation/wonju/run.csv) · [JSONL](docs/validation/wonju/run.jsonl) · [Annotated MP4](docs/validation/wonju/run.mp4) |

The 182.4-second benchmark is a separate complete run. Playback was paced at 10 FPS. The event count includes 485 closing-path, 413 unknown-obstacle, 310 critical forward-collision and 155 lane-departure records. These counts measure emitted alerts, not accuracy or distinct incidents.

<details>
<summary><b>Read the bench log and reproduce the tests</b></summary>

[Bench output](docs/validation/bench.txt) lists the initial state, upgrade, settled speed, bad patch, recovery, lights, wipers, seat, spoof, recovery, stress injection and final state in that order. Speed uses tenths of a km/h. Outputs advance through bit masks 1, 3 and 7. The rejected count stays at one after isolation clears. Thermal drift reaches 18 and speed drops to 40 km/h.

Run the supervisor test on QNX with other cockpit sessions closed.

```sh
cd "$HOME/visiondrive/real-road/cockpit"
sh run-cockpit.sh --test
```

Run the three host checks for tracking, lane and obstacle processing, and alerts from PowerShell with GNU C++ installed.

```powershell
New-Item -ItemType Directory -Force build | Out-Null
g++ -std=c++17 -Ivisiondrive/include visiondrive/tests/test_visiondrive.cpp visiondrive/src/adas_analyzer.cpp visiondrive/src/lane_detector.cpp visiondrive/src/tracker.cpp -o build/vision-tests.exe
.\build\vision-tests.exe
```

</details>

## Build and run

Use Windows with QNX SDP 8.0, ARM64 compiler support, OpenSSH and FFmpeg with libx264. Initialize the SDK environment if installed outside the default path in the build scripts. The Pi needs QNX Screen, FFmpeg, SSH and the TensorFlow Lite runtime with the C API. See [Pi setup](docs/qnx-pi4-setup.md) and [runtime notes](visiondrive/PLATFORM.md).

From the repository root in PowerShell, set the target to your Pi login and address.

```powershell
.\scripts\build-qnx.cmd
.\visiondrive\build-qnx.cmd
.\visiondrive\fetch-model.ps1
.\visiondrive\fetch-road.ps1
$pi = 'qnxuser@PI_ADDRESS'
.\visiondrive\deploy.ps1 -Target $pi -Video '.\build\visiondrive\wonju-road.mp4' -RemoteFolder 'visiondrive/real-road'
ssh $pi
```

In the QNX shell run

```sh
sh "$HOME/visiondrive/real-road/run-road.sh"
```

Select **Assist → Road footage → Full screen** for the detector. Open **Health → Vehicle lab** to try the update, zones, twin and V2X scenarios. Use **Dashboard** for the simulated highway.

## Repository map

| Directory | Contents |
|---|---|
| [src](src) · [include](include) | C cockpit, IPC, supervisor, shared telemetry interface |
| [visiondrive](visiondrive) | C++17 perception, CMake, model and video downloaders, deployment |
| [assets](assets) · [scripts](scripts) | Blender scene, baked frames, artwork, build and launch scripts |
| [tests](tests) · [VisionDrive tests](visiondrive/tests) | Cockpit smoke tests and perception unit tests |
| [Media](docs/media) · [Validation](docs/validation) | Submission videos, captions, screenshots, logs and annotated output |

[Detailed cockpit manual](docs/cockpit.md) · [Feature guide](docs/cockpit-features.md) · [Perception guide](visiondrive/README.md)

## Contributors

[PRIY4DH4RS4N-D](https://github.com/PRIY4DH4RS4N-D) developed HANZO SDV with assistance from **OpenAI Codex** throughout implementation. See the [contribution details](CONTRIBUTORS.md) and [public attribution record](.env/attribution.env).

## License

The original HANZO SDV software and documentation are available under the [MIT License](LICENSE). Third-party assets and dependencies retain their respective licenses.

Road footage comes from [Choi Kwang-mo’s Wonju drive](https://commons.wikimedia.org/wiki/File:2020-04-16_원주시_도로주행.webm) under CC0. The [model script](visiondrive/fetch-model.ps1) retrieves the pretrained quantized detector. See the [Barlow font license](assets/Barlow-OFL.txt). The QNX SDK and target runtime are external dependencies.
