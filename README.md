# Scaled Voltmeter

An Arduino-based digital voltmeter that reads an analog voltage and displays it
scaled into arbitrary engineering units (e.g. show `0–1000` for an input range
of `0–10 V`). Built for an ATmega328 (Arduino Pro/Uno @ 16 MHz) and a TM1638-style
8-digit 7-segment display + button board.

The display is split into two 4-digit rows:

- **Up row** — the live scaled measurement
- **Down row** — the configured full-scale output value (and edit values when in menus)

## Features

- Live analog measurement with smoothing via [ResponsiveAnalogRead](https://github.com/dxinteractive/ResponsiveAnalogRead)
- Configurable linear scaling from an input range to an output full-scale value
- Voltage **offset** and **calibration coefficient** correction
- Settings persisted to **EEPROM** across power cycles
- On-device menu driven by 4 buttons (Enter / Back / Up / Down)
- Optional code-locked advanced menu items

## Hardware

| Signal | Pin | Notes |
| ------ | --- | ----- |
| `DIO`  | D5  | Display data I/O |
| `CLK`  | D4  | Display clock |
| `STB`  | D3  | Display strobe |
| `BTD`  | D2  | Button data (input, pull-up) |
| `ANALOG_INPUT` | A0 | Measured voltage |
| `ANALOG_FILTER_INPUT` | A1 | Auxiliary/filter input |

Input is divided down by a resistor network (`R1 = 2200 Ω`, `R2 = 1000 Ω`); the
conversion constant is captured in `VOLTAGE_COEFFICIENT`. Adjust these to match
your divider.

See `docs/` for reference photos of the assembled unit.

## Building & Uploading

This is a [PlatformIO](https://platformio.org/) project (`platformio.ini`).

```sh
# Build
pio run

# Upload to the board
pio run --target upload

# Serial monitor (9600 baud)
pio device monitor
```

## Usage

In normal **Display mode** the up row shows the scaled reading and the down row
shows the configured output scale.

- **Enter the menu** — hold `Enter` for ~3 seconds.
- **Navigate** — `Up` / `Down` move between menu items.
- **Edit a value** — press `Enter` on an item; `Up`/`Down` change the digit at the
  cursor, `Enter` advances the cursor (and saves on the last digit), `Back` moves
  the cursor left or exits.
- The menu auto-exits to Display mode after ~10 s of inactivity.

### Menu items

| Item   | Label   | Description |
| ------ | ------- | ----------- |
| Scale  | `o.scl` | Output full-scale value (what the input range maps to) |
| Lock   | `code`  | Access code for advanced items |
| Range  | `i.rng` | Input range (volts) |
| Offset | `i.off` | Voltage offset correction |
| Cal    | `cal`   | Calibration multiplier |
| Back   | `back`  | Exit the menu |

Settings are written to EEPROM whenever an edit is saved, so they survive
power cycles. A magic byte (`0x42`) marks initialized EEPROM; on first boot the
defaults are written automatically.
