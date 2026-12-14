# AI Platform

Firmware project for the **companion AI module**, an ESP32-S3 DevKitC-1 (N16R8: 16 MB flash, 8 MB
PSRAM). It is a separate ESP-IDF project (its own `CMakeLists.txt` and `sdkconfig`), not a component of
the ESP32-C6 irrigation firmware in the repository root (`../../`).

## Role

The ESP32-C6 irrigation computer asks this module how much to add to a watering, and the module answers
from the weather. The module knows nothing about plants or lines.

* **The C6 firmware is the same with or without the module.** The base program always comes from the
  configuration, and the C6 always adds an amount to it (minutes, possibly negative). Without the module
  the amount is a fixed addition per season from the configuration; with the module the C6 asks for it.
* **A request** carries the date and time, the current sensor values and the part of the program the
  answer needs (for example the base time, the time to the next watering, the confidence level). The
  answer is the minutes to add or take away.
* **Heat events:** the C6 also asks the module to check the weather for a heat event; a detected event
  starts the emergency watering of the lines that allow it ([Irrigation Plan](../../doc/IrrigationPlan.md#emergency-watering)).
* **The weather history belongs to the C6.** It keeps the 10-minute sensor history in a ring buffer in its
  flash. The module keeps a copy and asks the C6 for the history when it starts or sees a gap, so it can be
  disconnected and connected again at any time.
* Inference always runs standalone on the ESP32-S3. No external network and no weather forecast service.
* The module also drives the LCD2004 display.

## Engine and model bundle

The firmware is a **generic engine** that loads a **model bundle**: a set of data files, made outside this
repository. The firmware is the same whatever bundle it runs.

* **The model of the project is private:** its bundle, what is in it and how it is made are not in this
  repository.
* **Test bundle:** [model/test_bundle](model/test_bundle) has the same format with synthetic content, to
  show and test the engine. It is a demo and says nothing about the real model. `vectors.json` in it holds
  inputs and expected outputs for the engine tests.
* **Model update:** a new bundle is data, not new firmware, and its files always go together in one
  version. It reaches the C6 by the same mechanism as an irrigation program, and the C6 writes it to the
  S3, so the S3 needs no connection of its own ([Self-update](../../README.md#self-update)). The binary
  format on the S3: Q38.
* LightGBM itself does not run on the S3. A full bundle is a few MB, well inside the 16 MB flash.

## Evaporation (ET0)

The reference evaporation is calculated with the FAO-56 Penman-Monteith formula, hourly form, from the
station's own sensors: temperature, humidity, wind speed, radiation and the
measured air pressure. The Python scripts in [training/script](training/script) are the reference
implementation; the C++ code on the device must give the same numbers.

| Script | Does |
|---|---|
| `et0_hourly.py` | Hourly ET0 from the merged table. |
| `et0_test.py` | Test 1: FAO-56 Example 19. Test 2: compares a new run with the test vectors. |
| `et0_check.py` | Sanity check: mean ET0 per month, total per year. |

```bash
python3 training/script/ims_merge.py <raw_dir> <work_dir>/merged.csv
python3 training/script/et0_test.py training/gen/et0_test_vectors.psv
python3 training/script/et0_hourly.py <work_dir>/merged.csv <work_dir>/et0_hourly.csv --wind-height <m>
python3 training/script/et0_check.py <work_dir>/et0_hourly.csv
```

  intermediate value and the result. The C++ code on the device must reproduce them exactly.
  published. `<work_dir>` must be outside the repository.
* The method in detail: [CLAUDE.md](CLAUDE.md), section "Evaporation".

## Power

| State | S3 |
|---|---|
| Mains on | On |
| Backup battery (24 V, later) | **Off** (with Wi-Fi) |
| Power cut, no backup battery | Off |

It is fed 5 V from the main box buck converter. It has no battery of its own: the lithium battery is
connected to the C6 only. It is a mains-only feature, so the LCD is off with it.

**Later, backup battery mode (on demand):** when the system runs from the 24 V backup battery, the C6
can switch the S3 on with TCA9555 P13 to get a forecast, and switch it off again. The S3 gets the history
from the C6 when it starts.

## Link to the ESP32-C6

UART between the two chips:

| C6 | S3 |
|---|---|
| GPIO 6 (TX) | GPIO 18 (RX) |
| GPIO 7 (RX) | GPIO 17 (TX) |

The pins are as wired on the mainboard (`../../hardware/mainboard/README.md`). The C6 asks and the S3
answers (section "Role"); the S3 asks the C6 for the history. The wire format is **TBD** (Q39). Keep the
payload layout independent of the transport, as the C6 `protocol` component does (see
`../../doc/stractures.md`).

## LCD2004

I2C backpack on the S3's own I2C bus, not the C6 sensor bus. S3 pins, as wired on the mainboard:

| Function | S3 GPIO |
|---|---|
| I2C SDA | 8 |
| I2C SCL | 9 |
| Key panel (4 keys on a resistor ladder, ADC1 channel 3) | 4 |

The LCD has no power switch of its own: it is fed from the switched 5 V line, together with the S3.
GPIO 5 to 7 are free.

The display wakes on the WAKE/OK key and switches off after N minutes. The pins avoid the S3 strapping pins
0/3/45/46, the USB pins 19/20 and the octal-PSRAM pins 35-37 on N16R8 boards.

## Project setup

* Target: `esp32s3`, ESP-IDF v6.1, C++20, exceptions and RTTI off (same conventions as the C6 project).
* The project skeleton is in `main/`.

```bash
. ~/esp/esp-idf/export.sh
idf.py set-target esp32s3
idf.py build
idf.py -p <PORT> flash monitor
```

## Open items

Open points of the module firmware: [Open Questions](../../doc/OpenQuestions.md#ai-module), Q38, Q39, Q41.
