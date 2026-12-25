# Battery wiring

![Wiring diagram](img/wiring.png)

The wire colours in the diagram are the ones used in the original build. Yours may differ.

## Parts

| Part | Purpose |
|---|---|
| ESP32-2432S028R (CYD) | Processor, display, touch, SD slot |
| 3.7 V 2000 mAh Li-Po with protection circuit | Power |
| TP4056 USB-C with protection (the version with OUT+/OUT- pads) | Charging and battery protection |
| MT3608 | Boosts 3.7 V to 5 V |
| KCD11 switch | On/off |
| 2 × 100K resistor | Halves the battery voltage for measurement |
| 2 × JST 1.25 mm 4-pin cable | P1 (power) and P3 (measurement) connectors |

## Connections

| From | To |
|---|---|
| Battery + | TP4056 **B+** |
| Battery - | TP4056 **B-** |
| TP4056 **OUT+** | Switch, terminal 1 |
| Switch, terminal 2 | MT3608 **VIN+** |
| TP4056 **OUT-** | MT3608 **VIN-** |
| MT3608 **VOUT+** (5.0 V) | CYD P1 **VIN** |
| MT3608 **VOUT-** | CYD P1 **GND** |
| Switch, terminal 2 | 100K → CYD P3 **IO35** |
| CYD P3 **IO35** | 100K → CYD P3 **GND** |

P1 order: VIN, TX, RX, GND. P3 order: GND, IO35, IO22, IO21. **Go by the labels printed on the board.** JST cable colours are not standardised; trace every wire with a multimeter.

The resistors are only needed for the battery gauge. The device runs without them.

## Safe order

A shorted Li-Po battery can catch fire. Work on a non-flammable surface and never leave both battery wires exposed at the same time.

1. **With the battery disconnected**, solder the TP4056, switch and MT3608 together. Do **not** connect the MT3608 output to the CYD yet.
2. Check with a multimeter that there is no short between plus and minus.
3. Measure the battery polarity: is the red wire really positive? Do not trust plug colours.
4. Connect battery minus to B- first, then plus to B+. Insulate every joint.
5. If OUT+/OUT- reads about 0 V, the protection circuit may be asleep: connect the TP4056 to a USB charger for a few seconds.
6. Switch on. Turn the small screw while measuring the MT3608 output until it reads **5.0 V**. The first 10 or more turns may have no effect.
7. Switch off and on again and confirm it still reads 5.0 V. Switch off.
8. Connect VOUT+ and VOUT- to P1, check the polarity once more, then switch on.
9. If you fitted the resistors, enable **System → Battery Gauge**.

If your multimeter only shows whole volts, the **System → Voltmeter** screen gives two decimals: MT3608 output → 100K → IO35 → 100K → GND, with the CYD powered over USB. Do not measure more than 6 V this way.

**Rules**

- Switch **off** before plugging USB into the CYD. Two 5 V sources must not be joined.
- Keep the switch **off** while charging; the charging cable goes into the TP4056.
- Never use a battery that is swollen, crushed or getting hot.
