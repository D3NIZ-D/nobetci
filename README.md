# Nöbetçi

A pocket-sized wireless security monitor that **only listens**. It runs on the ESP32-2432S028R ("Cheap Yellow Display") and detects deauth floods, evil-twin networks, Bluetooth trackers and hidden Wi-Fi cameras.

*Nöbetçi (nuh-bet-chee) is Turkish for "the one on watch".*

| Home | During an attack (sample data) | Camera search (sample data) |
|---|---|---|
| ![Home screen](docs/img/home.png) | ![Deauth alarm](docs/img/watch_alarm.png) | ![Camera search](docs/img/camera.png) |

| The real device | Listening for cameras | Locating a Bluetooth device (address hidden) |
|---|---|---|
| ![Nöbetçi running on the board](docs/img/photo_home.jpg) | ![Camera search on the board, two distant smart devices heard](docs/img/photo_camera.jpg) | ![Locate screen on the board showing a far signal](docs/img/photo_locate.jpg) |

> **Status: 0.3.0, built and running on real hardware.** Checked on the device: display, touch, the Wi-Fi and Bluetooth screens, the camera search picking up nearby devices, SD card detection and formatting, the voltmeter, and running from the battery for more than 10 minutes. Some parts, such as the alarm against a real attack and the battery gauge, are not yet verified on hardware.

## Features

| Screen | What it does |
|---|---|
| **Attack Watch** | Hops over channels 1-13 and counts deauth/disassoc frames. Raises an alarm at 10 frames within 5 seconds and stays on a channel that shows activity. |
| **Networks** | Lists nearby 2.4 GHz networks without sending probe requests. Your own network can be saved as trusted. |
| **Evil Twin** | Warns when a trusted network name appears without encryption or from an unknown device. |
| **Bluetooth** | Highlights AirTag, SmartTag, Tile and Google network trackers, and detects popup spam. |
| **Find Camera** | Looks for hidden Wi-Fi cameras by vendor address, camera network name and **constant video-like upload**. A Motion Test measures whether a suspicious device reacts to movement in the room. Includes a step-by-step room check guide. |
| **Locate** | Shows the live signal strength of a selected device and whether you are getting closer. |
| **System** | SD card test, brightness, battery gauge, touch calibration, voltmeter. |

Events are written to the SD card as CSV. The device also works without a card; events then only go to the USB serial port.

## How hidden cameras are found

Packets on an encrypted network cannot be read, but who sends how much is visible. Without joining any network, Nöbetçi checks:

1. **Brand:** does the MAC address belong to a camera vendor or a low-cost Wi-Fi module?
2. **Network name:** does it look like the setup network of a spy camera (`MV` + digits, `IPC_...`)?
3. **Behaviour:** does the device constantly send far more than it receives? This is what catches cameras of unknown brands.
4. **Motion Test:** stay still three times, move three times. A camera sends more data when the picture changes.

| Suspicious device | Motion Test |
|---|---|
| ![Device details](docs/img/camera_details.png) | ![Motion Test result](docs/img/motion_reacts.png) |

The approach is inspired by published work: DeWiCam (Cheng et al.) and Liu et al., MobiSys 2018. The accuracy figures in those papers do not apply to this device. A phone on a video call or a computer uploading a backup can cause a false alarm, and a camera streaming at a constant rate may not react to the Motion Test.

## Limitations

Do not trust a result without knowing these:

- **2.4 GHz only.** The ESP32 cannot hear 5/6 GHz networks.
- **One channel at a time.** A short attack can be missed while the device is on another channel. Lock the channel you suspect.
- **The address in a deauth frame is not the attacker's.** Attackers usually spoof the access point. The screen shows the targeted network.
- **An empty camera list does not mean there is no camera.** Wired, SD-card, powered-off and 5 GHz cameras are not heard. A match alone is not proof either: Espressif chips are also found in light bulbs.
- **An "unknown access point" may be a mesh node or a second router.** That is why it is a WARN, not a HIGH.
- **Trackers change their address.** The same tag may show up as a new device after a while.

## Installation

Step-by-step guide: [docs/SETUP.md](docs/SETUP.md). Short version:

```sh
pip install platformio
pio run -t upload
pio device monitor
```

One build supports boards with either an ILI9341 or an ST7789 panel; the panel is detected at boot.

Battery wiring and parts list: [docs/WIRING.md](docs/WIRING.md)

## Development

```
lib/core   Detection logic. Hardware independent, tested on a PC.
lib/ui     Screen drawing. The same code runs on the device and on a PC.
src        Radio, SD card, display driver and main loop.
test       Unit tests (with AddressSanitizer + UBSan).
tools      Generators for fonts, the vendor table and screenshots.
```

```sh
bash test/run.sh             # detection tests
bash tools/render_screens.sh # regenerates the images in docs/img
```

All data received over the air is treated as untrusted: network names are cleaned of control characters and CSV formula injection, and the packet parsers are tested with malformed input.

## Legal

The device does not attack, does not join networks and does not record packet contents. MAC addresses may still count as personal data: keep logs only for your own environment or where you have permission, and do not use the device to track people.

Licence: [MIT](LICENSE). Third-party components: [docs/LICENSES.md](docs/LICENSES.md). The idea was inspired by [ESP32 Marauder](https://github.com/justcallmekoko/ESP32Marauder); none of its code is used.
