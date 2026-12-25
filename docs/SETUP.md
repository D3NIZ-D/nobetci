# Setup

You need an ESP32-2432S028R board, a USB cable that **supports data**, and a computer. The battery must not be connected at this stage.

## Option 1: Flash from the browser (no software to install)

1. Download `nobetci-0.3.0-cyd.bin` to your computer.
2. Connect the board over USB.
3. Open https://espressif.github.io/esptool-js/ in Chrome or Edge.
4. Set **Baudrate** to **460800** and click **Connect**. Pick the port named "USB-SERIAL CH340" ("usbserial" on a Mac).
5. In **Flash Address**, replace `0x1000` with `0x0`.
6. Click **Choose File** and select the `.bin` file.
7. Click **Program**. When it finishes, press the **RST** button on the back of the board once.

If you get stuck:

- **Port not listed:** the cable may be charge-only, try another one. Windows may need the CH340 driver.
- **Cannot connect:** hold **BOOT**, click **Connect**, release once connected.
- **Stops halfway:** set Baudrate to **115200**.

### Updating

Flash `nobetci-0.3.0-update.bin` from the same page with **Flash Address** `0x10000`. Touch calibration and trusted networks are kept.

## Option 2: Build from source

1. Install Python 3.10-3.13, then run `pip install platformio` in a terminal.
2. Run `pio run -t upload` in the project folder. The first build downloads the tools and takes a while.
3. Watch the boot messages with `pio device monitor`.

## First boot

1. Arrows appear on the screen. Touch the corners they point to, one by one, **with the stylus**.
2. On the home screen, test your card with **System → SD Card Test → Start**. The **Format** button erases everything on the card after a confirmation.
3. In **Networks**, tap your own network, then **Trust**. Repeat for every entry if you have a mesh or a second router.
4. Open **Attack Watch**. It should normally say "All quiet".

If touches drift, hold the **BOOT** button on the back for 3 seconds to recalibrate.

## Checklist

| Try | Expected |
|---|---|
| Tap every tile on the home screen | The right screen opens; the top left corner goes back |
| Networks → Refresh | Your 2.4 GHz network is listed within seconds |
| Bluetooth | Nearby devices appear |
| Your network → Locate, walk to the router | The number approaches 0 and it says "Getting closer" |
| Find Camera, with a phone running an IP camera app on 2.4 GHz | After a few minutes the phone is listed with "constant upload" |
| Switch between screens 20 times | No freeze or reboot |

If something goes wrong, save the output of `pio device monitor`.
