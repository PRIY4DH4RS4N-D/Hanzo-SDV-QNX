# HANZO SDV

An on-device software-defined vehicle cockpit for QNX 8 on Raspberry Pi 4. The metallic red interface runs natively through QNX Screen. A separate 50 ms supervisor receives four simulated zone heartbeats through QNX message passing and publishes telemetry to the cockpit. The display accepts QNX multitouch, mouse and keyboard input.

## Launch and drive modes

The 15-second opening reveals the HANZO wordmark, pulses the coupe's headlamps in a dark studio, tracks along the QNX door and cuts to the rear lights and dissolves into the moving highway. Use **Skip intro**, Space or Enter to go straight to the dashboard. Use **Overview → Replay intro** to watch again.

The Blender renders in `assets/studio` are included in the build. To regenerate them on Windows, install Blender's Python module with `python -m pip install bpy==4.3.0 Pillow` using Python 3.11. Run `python scripts/render-hanzo.py` and `python scripts/render-hanzo.py --road`. Copy the resulting `hanzo-hd.rgb` and `road-coupe.rgba` from `build/review/studio` into `assets/studio`. Run `python scripts/render-hanzo.py --intro` to rebuild the two 32-frame 1024?468 shots directly in `assets/studio`. Deploy `flank.rgb` and `tail.rgb` next to `hanzo-hd.rgb`. The cockpit preloads them before starting the 15-second clock and interpolates adjacent frames during playback. See the [VisionDrive guide](visiondrive/README.md) for on-device inference and deployment.

The dashboard puts speed on the left, battery and route on the right, and animated traffic on the centre road. **Drive modes**, **Vehicle studio** and **Valet parking** are one tap away. Orbit the coupe in the studio with drag, pinch, zoom controls or **Auto orbit**. The [feature guide](docs/cockpit-features.md) covers the bench scenarios and controls.

The highway cycles through Daylight, Twilight, Night, Winter, Autumn and Rain. Each scene takes ten seconds, including a crossfade into the next. In **Settings ? Profiles**, **Next scene** advances the sequence and **Pause cycle** freezes it. Pointer proximity lights the glass controls and subtly shifts their labels. Reduced motion uses manual scene selection and suppresses the particles and hover motion.

## Automated valet parking

Open **Valet parking**, select a bay and start parking. The model follows the drawn trajectory. Place an obstacle to hold the maneuver, then clear it to continue. Retrieve returns the parked car to drop-off. This is an independent garage simulation rendered locally through QNX Screen.

## Try the cockpit

- **Cruise** or `1` brings all four zones online and accelerates to 66 km/h.
- **Obstacle** or `2` moves a simulated vehicle into range and shows braking to a stop.
- **Zone Loss** or `3` drops the rear-zone heartbeat. The supervisor detects the 500 ms timeout and brings the simulated vehicle to a stop.
- **Overheat** or `4` raises the simulated pack temperature to 68 C and limits speed to 28 km/h.
- `H`, `A`, `N`, `V`, `D` and `S` open the six views. `Tab` and `Shift+Tab` move focus, `Enter` activates controls, and arrow keys adjust a focused slider. `Esc` closes the active dialog or exits the cockpit and stops its two background processes.
- Drag the digital twin to orbit it. Use two fingers to pinch and rotate, or use the on-screen zoom controls. Drag the map to pan it. Swipe across open space at the bottom to change views.
- Hold the dashboard telemetry tile or press `Q` for a radial quick-access menu. Change theme, select a driver, and turn on reduced motion under **Settings → Profiles**. The Pi saves those preferences to `~/.hanzo-sdv-profiles`.

### Six cockpit views

- **Dashboard** shows speed, motor RPM, gear and drive mode, battery, estimated range, energy consumption, trip distance, average speed and moving time. Tap the telemetry tile for trip details. Try scenarios 1–4 to see the alerts alongside the animated lane and traffic display.
- **Assist** has Driver assist, 3D / cameras and Driver monitor tabs. Trigger following traffic, lane drift or a blind-spot alert. At 24 m or less the supervisor commands a simulated emergency stop. The 3D / cameras tab contains the interactive digital twin, selectable components, exploded view, parking proximity and reconstructed camera angles. Driver monitor provides attention, fatigue and distraction scenarios.
- **Navigation** has Route, Traffic and Media tabs. Choose a route and pan or zoom the offline map. Try the traffic layer, then play or scrub one of the three original local tracks. Audio uses the Pi's default QNX output.
- **Controls** has Comfort, Drive settings and Body tabs. Adjust temperature, fan, seat comfort and ambient lighting. Change drive mode, gear, steering response and regeneration. Test the simulated windows, doors, hood, trunk and central lock. The supervisor blocks reverse while moving.
- **Health** has Diagnostics, Telemetry and Predictive tabs. See QNX loop jitter, ECU heartbeats, event history, diagnostic codes, tire pressure, battery temperatures and trend charts. **Run health scan** evaluates the current bench telemetry against deterministic thresholds.
- **Settings** has Profiles, Connectivity and Software tabs. Save three drivers' preferences, change motion and palette, and view the Pi's Wi-Fi status. Explore the phone and voice demos, V2X beacons, local telemetry snapshot, and staged OTA installation and rollback.

QNX message passing, control-loop timing, Wi-Fi interface status, driver preference storage, local telemetry export and audio playback use the Pi. The project uses a simulated vehicle, traffic, GPS, sign detection, camera renderings, monitoring alerts, predictive health signals, Bluetooth and phone flows, voice, SOS, V2X and OTA package states. The connectivity demo writes to `~/hanzo-sdv-bench-snapshot.json` after **Sync bench snapshot** completes.

### Motion and interaction

- **Instruments** have a startup fade, dial sweep, smooth speed arc, moving speed marker, RPM count-up, battery charge fill, range interpolation, moving lane marks, approaching lead vehicle, collision brackets and a braking pulse.
- **Navigation and feedback** use a sliding active indicator, page and tab entrances, a trailing accent, hover elevation, border illumination, press compression, ripple feedback, keyboard focus, animated switches, panel dimming, sliding dialogs, expanding radial shortcuts, toast entrance, dismissal and a time indicator.
- **Digital twin** supports automatic orbit, drag rotation, tilt, pinch zoom, gesture twist, camera transitions, roof lift, battery separation, wheel spread, rotating spokes, suspension motion, door swing, hood and liftgate opening, window travel, energy packets and parking pulses.
- **Map and media** use map pan and zoom, a moving route marker, route progress, playhead scrubbing, an animated waveform, and playback progress. Cabin controls animate the temperature, fan, ambient light and volume sliders. Drive settings animate the gear indicator.
- **Health and settings** animate speed, temperature and jitter trend plots, network packets, heat and score changes, the health scan and its progress bar, V2X activity, local export progress, OTA stages, theme changes and ambient light. Reduced motion skips most decorative movement while retaining progress and state feedback.

## Build and install

Build with `scripts\build-qnx.cmd` from Windows. It uses QNX SDP 8 for `gcc_ntoaarch64le` and builds the two executables in `build\cockpit`. Run `--test` on the Pi to check the scenario speeds, adaptive cruise and reverse interlock. Run `--tour` to walk through all 17 layouts and exercise the media path.

### Offline install from the existing QNX card

1. Shut down the Pi with `sudo shutdown -b`. Unplug its power once shutdown completes and insert the microSD card in Windows.
2. Open the FAT boot partition that contains `config.txt` and `qnx_sdp.ifs`. Create a folder named `hanzo-sdv` and copy the contents of `build\cockpit` into it. The same files are in `build\HANZO-SDV-QNX-Pi4.zip`. If Windows offers to format a partition, cancel it.
3. Safely eject the card, put it back in the Pi, and boot. Sign in as `qnxuser` from the QNX Welcome screen's Terminal and run the commands below.

```sh
sh /boot/hanzo-sdv/run-cockpit.sh --install
sh "$HOME/HANZO-SDV/run-cockpit.sh" --test
sh "$HOME/HANZO-SDV/run-cockpit.sh"
```

You can also run the installer from a FAT USB drive if its files are visible in QNX. Use `mount` to find its mount point and substitute it for `/boot` in the first command. [QNX USB filesystem mounts](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.dev_pub/topic/usblauncher_filesystem_mounting.html)

### Install over SSH

From Windows PowerShell, replace `PI_IP` with the Pi's address. The laptop and Pi need to be on the same reachable network.

```powershell
$pi = 'qnxuser@PI_IP'
ssh -m hmac-sha2-256 $pi 'mkdir -p ~/HANZO-SDV'
scp -o 'MACs=hmac-sha2-256' .\build\cockpit\corex-service .\build\cockpit\corex-cockpit .\build\cockpit\run-cockpit.sh .\build\cockpit\Barlow-OFL.txt "${pi}:~/HANZO-SDV/"
ssh -m hmac-sha2-256 $pi 'chmod 755 ~/HANZO-SDV/corex-service ~/HANZO-SDV/corex-cockpit && sh ~/HANZO-SDV/run-cockpit.sh --test'
```

Launch `sh "$HOME/HANZO-SDV/run-cockpit.sh"` from the Pi's Terminal. The supervisor records state transitions in `~/HANZO-SDV/supervisor.log`. [QNX SSH and login](https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/interacting-with-the-system.html)

## Check the display and touch

The cockpit fits its layout to the active display and preserves its aspect ratio. `drm-detect-displays` on the project Pi showed HDMI connectors only. The 4.3-inch ribbon-only panel matches the description of Waveshare's 800×480 DSI LCD, whose vendor setup uses Raspberry Pi OS display and touch drivers. The installed QNX image has no detected DSI output for that panel. [Waveshare 4.3-inch DSI LCD](https://www.waveshare.com/wiki/4.3inch_DSI_LCD)

QNX's Pi Quick Start guide documents HDMI displays with USB touch input. For that hardware, confirm the touch controller in `hidview`, then tap a scenario and look for `Input touch` in the cockpit log when launched with output redirected. [QNX touch and display setup](https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/next-steps.html)

The Pi Camera Module 2 can be assessed separately. The front sensor view in this build uses simulated data. [QNX supported cameras](https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/next-steps.html)

## Cockpit artwork

The coupe, traffic and parking vehicles use native depth-tested 3D meshes from `scripts/make-coupe-mesh.py`. The coupe has geometry for both QNX door wordmarks. The side reveal and full orbit use the Blender studio sequence, and the dashboard camera is wide enough to keep the rear tyres above the shortcuts. Cars, motorcycles, vans and box trucks move through two perspective lanes at different speeds. The 3D renderer shades their body curves and lights independently of the weather backdrop.

Choose Carmine, Ruby, Carbon or High contrast under **Settings ? Profiles**. All four use metallic red accents. In all six weather scenes, distance drives the scenery parallax, roadside reflectors and lane stripes together. Reduced motion freezes this travel.

The weather plates in `assets/track-day.png`, `assets/track-winter.png`, `assets/track-autumn.png` and `assets/track-rain.png` were made with built-in ImageGen. Each prompt used the dusk track as the edit target and kept the wide camera fixed, with the vanishing point at 50% horizontally and 65% vertically. Requested changes were clear sunny daylight, snowy banks and blue-gray fog, copper autumn vegetation, and storm clouds over wet asphalt. `scripts/make-cockpit-weather.py` packs the local plates into the native renderer.
