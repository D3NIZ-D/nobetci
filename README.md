<p align="center">
  <img src="docs/img/banner.png" alt="Nöbetçi, a wireless security monitor that only listens">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/board-ESP32--2432S028R-f29a1f" alt="Board: ESP32-2432S028R">
  <img src="https://img.shields.io/badge/build-PlatformIO-2b6fd6" alt="Build: PlatformIO">
  <img src="https://img.shields.io/badge/radio-passive%20only-0e8f6a" alt="Radio: passive only">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-MIT-555" alt="Licence: MIT"></a>
</p>

<p align="center">
  <a href="#what-you-need">Parts</a> ·
  <a href="#wiring">Wiring</a> ·
  <a href="#build-it-step-by-step">Build</a> ·
  <a href="#install-the-firmware">Install</a> ·
  <a href="#screens">Screens</a> ·
  <a href="#how-hidden-cameras-are-found">Camera search</a> ·
  <a href="#limitations">Limitations</a>
</p>

**Nöbetçi** is a pocket-sized security monitor you can build yourself. It runs on the ESP32 "Cheap Yellow Display" and warns about deauth floods, evil-twin networks, Bluetooth trackers and hidden Wi-Fi cameras. It never attacks and never joins a network.

*Nöbetçi (nuh-bet-chee) is Turkish for "the one on watch".*

| The real device | Listening for cameras | Locating a Bluetooth device (address hidden) |
|---|---|---|
| ![Nöbetçi running on the board](docs/img/photo_home.jpg) | ![Camera search on the board, two distant smart devices heard](docs/img/photo_camera.jpg) | ![Locate screen on the board showing a far signal](docs/img/photo_locate.jpg) |

> **Status: 0.3.0, built and running on real hardware.** Checked on the device: display, touch, the Wi-Fi and Bluetooth screens, the camera search picking up nearby devices, SD card detection and formatting, the voltmeter, and running from the battery for more than 10 minutes. Some parts, such as the alarm against a real attack and the battery gauge, are not yet verified on hardware.

## What you need

![Photos of all parts](docs/img/parts.jpg)

| Part | Quantity | Needed for |
|---|:---:|---|
| ESP32-2432S028R board ("Cheap Yellow Display") | 1 | **Required** |
| USB cable that supports data | 1 | **Required**, for installing the firmware |
| 3.7 V 2000 mAh Li-Po battery with protection circuit | 1 | Battery power |
| TP4056 USB-C charger, the version with OUT+ / OUT- pads | 1 | Battery power |
| MT3608 step-up module | 1 | Battery power |
| KCD11 rocker switch | 1 | Battery power |
| JST 1.25 mm 4-pin cable | 1 | Battery power (one more for the gauge) |
| 100 kΩ resistor | 2 | Optional battery gauge |
| microSD card, FAT32 | 1 | Optional event log |

**Tools:** soldering iron, solder, multimeter, wire stripper, electrical tape.

> [!TIP]
> No soldering iron? Flash the board and power it over USB. Everything except battery power works.

## Wiring

![Wiring diagram](docs/img/wiring.png)

| From | To |
|---|---|
| Battery **+** / **-** | TP4056 **B+** / **B-** |
| TP4056 **OUT+** | Switch, terminal 1 |
| Switch, terminal 2 | MT3608 **VIN+** |
| TP4056 **OUT-** | MT3608 **VIN-** |
| MT3608 **VOUT+** (5.0 V) | Board P1 **VIN** |
| MT3608 **VOUT-** | Board P1 **GND** |

## Build it step by step

> [!WARNING]
> A shorted Li-Po battery can catch fire. Follow the full [safe order](docs/WIRING.md#safe-order), connect the battery only after the modules are soldered and checked, and never leave both battery wires exposed.

| 1. Charger and switch | 2. Step-up module |
|---|---|
| ![TP4056 soldered to the switch](docs/img/step1_charger.jpg) | ![MT3608 with four wires](docs/img/step2_booster.jpg) |
| Solder OUT+ to the switch and a wire to OUT-. | Solder the four wires, then check that plus and minus are not shorted. |
| **3. Battery** | **4. Set 5.0 V, then connect the board** |
| ![Battery connected to the TP4056](docs/img/step3_battery.jpg) | ![Nöbetçi running from the battery](docs/img/photo_home.jpg) |
| Check the polarity, solder minus first, then plus. Insulate every joint. | Turn the MT3608 screw until the output reads 5.0 V. Switch off, connect P1, switch on. |

> [!IMPORTANT]
> Switch **off** before plugging USB into the board, and keep it **off** while charging.

## Install the firmware

No software needed, only Chrome or Edge:

1. Download `nobetci-0.3.0-cyd.bin` from [Releases](../../releases).
2. Connect the board over USB and open the [ESP web flasher](https://espressif.github.io/esptool-js/).
3. Set **Baudrate** to `460800`, click **Connect** and pick the board's port.
4. Set **Flash Address** to `0x0`, choose the file and click **Program**.
5. Press **RST** on the back of the board.

Problems, updates, first boot: [docs/SETUP.md](docs/SETUP.md). To build from source:

```sh
pip install platformio
pio run -t upload
```

One build supports boards with either an ILI9341 or an ST7789 panel; the panel is detected at boot.

## Screens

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

The images below use sample data.

| Attack alarm | Camera search | Device details |
|---|---|---|
| ![Deauth alarm](docs/img/watch_alarm.png) | ![Camera search](docs/img/camera.png) | ![Device details](docs/img/camera_details.png) |
| **Motion Test** | **Bluetooth** | **Evil Twin** |
| ![Motion Test result](docs/img/motion_reacts.png) | ![Bluetooth screen](docs/img/bluetooth.png) | ![Evil Twin screen](docs/img/evil_twin.png) |

## How hidden cameras are found

Packets on an encrypted network cannot be read, but who sends how much is visible. Without joining any network, Nöbetçi checks:

1. **Brand:** does the MAC address belong to a camera vendor or a low-cost Wi-Fi module?
2. **Network name:** does it look like the setup network of a spy camera (`MV` + digits, `IPC_...`)?
3. **Behaviour:** does the device constantly send far more than it receives? This is what catches cameras of unknown brands.
4. **Motion Test:** stay still three times, move three times. A camera sends more data when the picture changes.

The approach is inspired by published work: DeWiCam (Cheng et al.) and Liu et al., MobiSys 2018. The accuracy figures in those papers do not apply to this device. A phone on a video call or a computer uploading a backup can cause a false alarm, and a camera streaming at a constant rate may not react to the Motion Test.

## Limitations

Do not trust a result without knowing these:

- **2.4 GHz only.** The ESP32 cannot hear 5/6 GHz networks.
- **One channel at a time.** A short attack can be missed while the device is on another channel. Lock the channel you suspect.
- **The address in a deauth frame is not the attacker's.** Attackers usually spoof the access point. The screen shows the targeted network.
- **An empty camera list does not mean there is no camera.** Wired, SD-card, powered-off and 5 GHz cameras are not heard. A match alone is not proof either: Espressif chips are also found in light bulbs.
- **An "unknown access point" may be a mesh node or a second router.** That is why it is a WARN, not a HIGH.
- **Trackers change their address.** The same tag may show up as a new device after a while.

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
