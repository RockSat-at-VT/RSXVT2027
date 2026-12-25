# bus-test: I2C and SPI bring-up for the NUCLEO-H533RE

Test firmware for issue #33 (I2C & SPI Drivers). It runs I2C and SPI checks against the BMI323 IMU (the part in `PCB/Workshops/sharedLib`) and reports PASS or FAIL over the ST-LINK virtual COM port. It also has a generic I2C ID table, so you can add each part once the inventory is confirmed.

## Where things live

| what | path |
|---|---|
| test app (menu, tests, config) | `Software/bus-test/` |
| I2C driver (`bt_i2c`) | `Software/common/drivers/i2c/` |
| SPI driver (`bt_spi`) | `Software/common/drivers/spi/` |
| BMI323 driver | `Software/common/drivers/bmi323/` |
| CubeMX build config | `Electrical/config/NUCLEO-H533RE/bus-test/` |

The build config stays under `Electrical/config` for now, because that's the only place `cli.py` looks for targets. Its CMakeLists pulls the sources from `Software/`. When `cli.py` moves over to `Software/config`, this folder can move with it.

The drivers include `bt_config.h` from the app for pins and timeouts, so a new app that uses them needs its own `bt_config.h`.

## Build and flash

```
python cli.py        # pick bus-test, then "Build and flash"
```

Then open a serial terminal on the ST-LINK port at **115200 8N1** (PuTTY, `screen`, the VS Code serial monitor, or the logger below). The I2C suite runs at boot. After that you can use the menu:

| key | test | needs |
|---|---|---|
| `a` | I2C suite: line check, scan, ID table, BMI323, soak | BMI323 wired for I2C |
| `b` | SPI suite: BMI323, soak, speed sweep | BMI323 wired for SPI |
| `1` | I2C idle levels (pull-ups present, bus not stuck) | |
| `2` | I2C scan 0x08–0x77 | |
| `3` | I2C ID table (`BT_I2C_DEVICES` in `bt_config.h`) | |
| `4` | BMI323 over I2C: reset, chip ID, config readback, sample sanity | board sitting flat and still |
| `5` | I2C soak: 2000 ID reads with error counts and worst-case latency | |
| `6` | I2C fault drill (20 s): short SDA/SCL to GND briefly and confirm it recovers | a jumper wire and you |
| `7` | SPI loopback at 167 kHz–10.7 MHz | jumper **PC1 → PC2**, nothing else on MISO |
| `8` | BMI323 over SPI | |
| `9` | SPI soak | |
| `0` | SPI speed sweep on the BMI323 (stays at or below its 10 MHz rating) | |
| `r` | force I2C bus recovery (9 SCL clocks + STOP) | |

Button B1 re-runs the boot suite. The green LED stays **solid** if the last test or suite passed and **blinks** if anything failed.

To make the SPI suite run at boot, add `BT_BOOT_SPI=1` to `target_compile_definitions` in the config's CMakeLists.

### Logging a run

```
pip install pyserial
python Software/bus-test/tools/bus_test_log.py            # runs 'a'
python Software/bus-test/tools/bus_test_log.py --cmd b
python Software/bus-test/tools/bus_test_log.py --cmd 2 --cmd 6
```

The script finds the ST-LINK port automatically, saves timestamped logs to `tools/logs/` (don't commit those), and exits with code 1 if any line starts with `[FAIL]`.

## Wiring (Nucleo side)

| signal | pin | notes |
|---|---|---|
| I2C1 SCL | PB6 | open-drain; **the Nucleo has no pull-ups**, so the breakout must have them (2.2–4.7 kΩ to 3V3) |
| I2C1 SDA | PB7 | |
| SPI2 SCK | PB2 | |
| SPI2 MOSI | PC1 | |
| SPI2 MISO | PC2 | |
| CS BMI323 | PC7 | driven high at boot, before anything else |
| CS spare | PC8, PC9 | set up as outputs, held high |
| VCP | PA2/PA3 (USART2) | goes to the ST-LINK USB; don't use these |
| 3V3 / GND | morpho | power the sensor from 3V3, not 5V |

Find where each pin sits on the morpho headers in the NUCLEO-H533RE user manual (UM3121) before you wire it. The H5 Nucleo layout is different from older Nucleo-64 boards.

**Pin-conflict check for this config:** none of the bus pins overlap SWD (PA13/PA14), the VCP (PA2/PA3), the user LED or B1. You still need to re-check against the **STM32H523VCT6 target boards** once their pinouts exist (`config/STM32H523VCT6/*` is still empty).

### BMI323 bus selection (important)

The BMI323 picks its interface at power-up: **CSB high = I2C**. The first falling edge on CSB switches it to SPI until it's power-cycled or soft-reset, so:

- **I2C:** CSB tied to VDDIO (or left on the breakout's pull-up). SDO sets the address: GND → `0x68`, VDDIO → `0x69` (change `BT_BMI323_I2C_ADDR` to match). Don't connect PC7.
- **SPI:** wire CSB to PC7 and SDO to MISO. The driver does the dummy read Bosch requires after power-up and after every soft reset.

You can't run both suites on one wiring. Re-wire and power-cycle between them.

## What "pass" means

- **Line check:** SCL and SDA both read high with the peripheral off. If SDA is low and SCL is high, a slave is stuck mid-byte and the test tries a recovery.
- **BMI323:** chip ID low byte = `0x43`. No fatal bit in ERR_REG. ACC_CONF/GYR_CONF read back exactly what was written (`0x4028`, `0x4048`: normal mode, 100 Hz, ±8 g, ±2000 dps). |a| within 0.75–1.25 g. All gyro axes under 10 dps. Temperature 0–60 °C. **Keep the board flat and still.**
- **Soak:** 0 bad reads out of 2000. Also check the stats line. Nonzero `recover` with 0 bad means retries are hiding a marginal bus (look at the pull-ups and wire length).
- **Fault drill:** the last read in the window succeeds, which means the bus recovered on its own after you released the short.
- **SPI sweep:** reports the fastest clean SCK. Plan to run flight at about half of that.

Register values match Bosch's `BMI323_SensorAPI` (`bmi3_defs.h`). Still confirm against the datasheet revision the team is using.

## Error and recovery behavior (for the "documented recovery" part of #33)

| fault | how it shows up | what the driver does |
|---|---|---|
| wrong address / part missing | NACK (`HAL_I2C_ERROR_AF`) | no retry, error returned right away |
| slave holding SDA low | BUSY or timeout | 9 SCL clocks on GPIO, manual STOP, peripheral re-init, retry up to 3× |
| bus error / arbitration lost | BERR / ARLO | same recovery + retry |
| SPI timeout | `HAL_TIMEOUT` | `HAL_SPI_Abort`, error counted, caller decides |
| SPI garbage (0x00 / 0xFF) | ID mismatch | flagged in test output; usually MISO wiring or the part is still in I2C mode |

Timeouts are 10 ms per transaction (`BT_I2C_TIMEOUT_MS`, `BT_SPI_TIMEOUT_MS`).

## Adding a new I2C part

Add a row to `BT_I2C_DEVICES` in `include/bt_config.h`:

```c
{ "name", 0xADDR, ID_REG, DUMMY_BYTES, MASK, EXPECTED_ID },
```

Then run `3`. For SPI parts, add a CS define, use `bt_spi_xfer()` with that CS, and copy the BMI323 SPI test pattern.

## Peripheral table (issue #33 step 1)

| part | role | VDD / VDDIO | bus | addr / CS | max clock | mode | startup / timing | status |
|---|---|---|---|---|---|---|---|---|
| BMI323 | 6-axis IMU | 1.71–3.6 V / 1.1–3.6 V | I2C or SPI (also I3C) | 0x68 / 0x69, or CS PC7 | SPI 10 MHz; I2C (verify FM+ in datasheet) | SPI mode 0 or 3 | soft reset 1.5 ms; dummy read for SPI | driver + tests here |
| _TBD_ | | | | | | | | |
| _TBD_ | | | | | | | | |
| motor / ESC | actuation | | **PWM + GPIO, not SPI** | | | | | separate issue |
