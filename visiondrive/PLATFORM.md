# HANZO platform implementation status

The current Pi 4 runs a QNX 8 engineering demonstration. Road perception
uses local video, a pretrained UINT8 SSD model, C++ tracking and heuristic
safety analysis. The cockpit, service and perception run in separate processes.
The simulator supplies vehicle telemetry through the existing QNX IPC layer.

## Hardware and middleware

Central compute is the Pi 4. Zone sensors and actuator interfaces require
physical controllers, power design, fault handling and integration tests.
CAN and LIN can serve local control while an Ethernet backbone carries
high bandwidth traffic. SOME/IP discovery and authenticated service access
require an implementation and interoperability tests. The current local IPC
does not provide those network services.

## Isolation and operating systems

The installed QNX image runs the application processes. Hypervisor partitioning,
Linux or AAOS guests, CPU budgets, device assignment and fault containment
require a supported board configuration and dedicated verification.

## Updates and connectivity

The cockpit update, rollback, cloud and V2X controls demonstrate workflows.
A deployable OTA system requires signed manifests, trusted keys, version and
compatibility checks, persistent boot-slot selection, power-loss testing,
health confirmation and automatic rollback. The current SD card has no
verified boot-slot implementation. Cellular and V2X need suitable hardware
and protocol integration. Local recorded-road perception works offline.

## Security and release evidence

Hardware root of trust, secure boot, key provisioning, authenticated services,
encrypted telemetry, IDS rules and incident handling require implementation
and validation against a threat model.

ISO 26262, ISO/SAE 21434 and UN R155 assessments are pending. Release evidence
must include hazard analysis, safety goals, requirements traceability,
fault-injection results, cybersecurity assessment, update recovery tests,
model accuracy by operating condition and independent review. QNX product
certification has its own product and configuration scope.

The UI exposes these integration states in Health → SDV platform.
The recorded-road launcher opens the highway after a 15-second intro. Overview → Vehicle lab opens the simulator. Assist → Road footage
opens the detector with a Full screen button.
Press F in the road tab to toggle the view.

## Vehicle lab

On the Pi, enter `cd ~/visiondrive/real-road/cockpit` while the cockpit runs.
Run `./corex-service signals` for a JSON status snapshot. The same executable
accepts the following bench commands over local QNX IPC.

| Commands | Expected simulation behavior |
| --- | --- |
| upgrade, bad-patch, restore | Raise the drive target by 8 km/h, fail a trial after 60 supervisor ticks, restore baseline |
| lights, wipers, seat | Toggle the corresponding simulated output bits 1, 2 and 4 |
| stress | Toggle thermal drift. The UI warns at 6 degrees and the model caps speed at 40 km/h at 12 degrees |
| spoof, recover | Inject a rejection event, suspend simulated beacons and resume the channel |

Package bit 0 selects B, bit 1 indicates a failed trial in progress and bit 2
records recovery. All package state here is volatile. The trial preserves the
last active limits while the health check runs. Driver presets load the
existing editable cockpit profiles. The simulated channel consumes no CAN
traffic and the thermal trend has no calibrated failure probability.

## Additional pretrained model experiment

The classify executable benchmarks an existing UINT8 MobileNet v1 ImageNet
classifier on an RGB24 frame. It checks input size and tensor types before
inference, then reports ten-run latency and the winning class index.
This experiment measures runtime compatibility. ImageNet scene classification
does not validate a driving safety function.

```sh
ffmpeg -nostdin -v error -y -i road.mp4 -frames:v 1 -vf scale=320:180 -pix_fmt rgb24 -f rawvideo classification.rgb
./classify /usr/lib/libtensorflow-lite.so classify.tflite classification.rgb
```

Model source
https://github.com/tflite-soc/tensorflow-models/blob/master/mobilenet-v1/mobilenet_v1_1.0_224_quant.tflite

On December 15, 2026 the QNX Pi 4 completed ten classification invocations
with mean latency 127.249 ms. The first road frame returned class index 406
and raw quantized score 59. A score is retained in its native quantized form.
This classifier runs as an explicit benchmark and is excluded from the
continuous detector loop to preserve the detector's processing budget.
