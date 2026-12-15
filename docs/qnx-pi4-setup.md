# HANZO SDV on Raspberry Pi 4

The first milestone is to boot QNX 8 on the Raspberry Pi 4 Model B, connect from Windows over Ethernet, and run `hello_qnx_aarch64` on the Pi.

## Prepare the microSD card

1. Use the **Raspberry Pi 4** Quick Start Target Image from QNX Software Center. The package ID is `com.qnx.qnx800.quickstart.rpi4`. QNX specifies a 32 GB or larger microSD card for this image and lists an 8 GB Pi in its required hardware. The separate Pi 4 board support package covers 2 GB, 4 GB, and 8 GB boards. To check the RAM, boot the Pi with HDMI connected and the microSD removed. The boot diagnostics screen shows the model and RAM on its top line. In Raspberry Pi OS you can also run `free -h`. [QNX Quick Start hardware](https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/intro.html) · [Pi 4 board support](https://www.qnx.com/developers/docs/BSP8.0/com.qnx.doc.bsp_raspberrypi.bcm2711.rpi4_8.0/topic/about.html) · [Raspberry Pi boot diagnostics](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html#boot-diagnostics)
2. In Raspberry Pi Imager, choose **Raspberry Pi 4** and **Use custom**, then select `build\qnx-image\rpi4\rpi4.img`. Under storage, select the 32 GB microSD reader. Writing the image erases the entire card. Skip Imager's OS customisation and wait for verification to finish. If Windows prompts you to format a partition afterward, cancel it and safely eject the card. [QNX flashing instructions](https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/install.html)

If you only have Wi-Fi, reconnect the flashed card to Windows and edit `wpa_supplicant.conf` on its FAT boot partition before first boot. Use the network block in the QNX guide with your own SSID and password, then eject the card again. [QNX Wi-Fi setup](https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/install.html)

## Connect and boot the Pi

1. With the Pi unplugged, insert the flashed microSD card in the slot on the underside of the board.
2. Connect an HDMI display to **HDMI0**, the micro-HDMI port beside the USB-C power connector. Select the HDMI input on the display. Connect a USB keyboard and mouse. For an HDMI touchscreen, connect its USB touch cable to the Pi and power the screen as specified by its manufacturer. If your screen uses only a DSI ribbon, use an HDMI monitor or TV for this check. [QNX display setup](https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/interacting-with-the-system.html)
3. Connect the Pi's Ethernet port to the same router your Windows PC uses, or connect the PC to the same Wi-Fi network you set up on the card. Leave the Camera Module 2 disconnected during the first boot.
4. Connect a **5 V, 3 A USB-C power supply** to the Pi. The QNX Welcome screen should appear after startup. Open its terminal. The initial username and password are both `qnxuser`. Run `uname -a` to verify the OS and `ifconfig` to find the Pi's IPv4 address if the Welcome screen does not show it. Change the `qnxuser` password with `passwd`. [Raspberry Pi 4 hardware](https://www.raspberrypi.com/documentation/computers/sbcs.html) · [QNX first boot and login](https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/interacting-with-the-system.html)

If SSH works but the display stays blank, check the cable and input selection, then run `drm-detect-displays` on QNX to see which modes the display reports. Before moving the SD card or a ribbon cable, run `sudo shutdown -b` and disconnect power after shutdown. [QNX display modes](https://qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/next-steps.html) · [QNX shutdown command](https://qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/s/shutdown.html)

## Run the HANZO SDV smoke test

In VS Code, the **QNX: Build AArch64** task rebuilds the executable using the QNX SDK at `C:\QNX\workspace`. The same build works from PowerShell in the repository folder.

```powershell
cmd.exe /d /c 'call C:\QNX\workspace\qnxsdp-env.bat && qcc -Vgcc_ntoaarch64le -Wall -Wextra -o build\hello_qnx_aarch64 src\hello_qnx.c'
```

From PowerShell, use `qnxpi.local` or replace it with the Pi's IPv4 address. The program should print `Process running successfully.` [QNX SSH and file transfer](https://qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/next-steps.html)

```powershell
Set-Location C:\SDV-CoreX
$pi = 'qnxuser@qnxpi.local'
ssh -m hmac-sha2-256 $pi 'uname -a && mkdir -p ~/bin'
scp -o 'MACs=hmac-sha2-256' .\build\hello_qnx_aarch64 "${pi}:~/bin/hello_qnx_aarch64"
ssh -m hmac-sha2-256 $pi 'chmod +x ~/bin/hello_qnx_aarch64 && ~/bin/hello_qnx_aarch64'
```

## Add the peripherals after first boot

- Test an HDMI touchscreen's USB touch input after the welcome screen works. If video works and touch does not, run `hidview` on QNX to see whether the USB controller appears. [QNX touchscreen setup](https://qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/next-steps.html)
- The Raspberry Pi Camera Module 2 uses the Pi 4's 15-pin **CAMERA** connector between micro-HDMI and the audio jack. With power disconnected, lift the connector latch, seat the ribbon with its contacts on the side opposite the latch, then close the latch. The current QNX image's camera list includes Camera Module 3. Treat live capture from Camera Module 2 as unverified and use the QNX camera simulation or recorded inputs for the first SDV demo. [Raspberry Pi camera installation](https://www.raspberrypi.com/documentation/accessories/camera-software.html#install-a-raspberry-pi-camera) · [QNX camera support and simulation](https://qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/next-steps.html)
- Start with simulated vehicle inputs, QNX process communication and fault handling, then show status on a laptop dashboard over Ethernet. The first on-target acceptance check is a verified QNX boot plus execution of `hello_qnx_aarch64`.
