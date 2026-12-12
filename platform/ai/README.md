# AI Platform

Firmware project for the **companion AI module**, an ESP32-S3 DevKitC-1 (N16R8: 16 MB flash, 8 MB
PSRAM). It is a separate ESP-IDF project (its own `CMakeLists.txt` and `sdkconfig`), not a component of
the ESP32-C6 irrigation firmware in the repository root (`../../`).

## Role

The ESP32-C6 irrigation computer streams the microclimate and water-supply data to this module. The
module forecasts the evaporation from its own model, so the system can prepare the plants for what is
coming (for example a hamsin).

* Inference always runs standalone on the ESP32-S3. It does not need the central server.
* No external network and no weather forecast service: the forecast comes only from the model and the
  collected data.
* The model is trained offline on a PC and pushed down to the module.
* The module also drives the LCD2004 display.

The training, the model inputs, the models and their results are in a private repository. An example
model will be published here, to show the evaluator at work.

## On the device

* **Tree evaluator:** LightGBM itself does not run on the S3, and there is no ML library on it. A small
  C++ tree evaluator reads the model file from flash and sums the leaves of the trees. A tree model is
  usually tens to hundreds of KB, so the flash does not limit the number of models.
* **Model update:** a new model is a data file, not new firmware. It reaches the C6 by the same mechanism
  as an irrigation program, and the C6 writes it to the S3, so the S3 needs no connection of its own
  ([Self-update](../../README.md#self-update)). Storage on the S3: Q38.
* **Inputs:** the model inputs are calculated on the device from the sensor history. They must be
  calculated exactly the same way on the PC and on the S3. History kept by the S3: Q40; too short a
  history: Q41.

## Evaporation (ET0)

The reference evaporation is calculated with the FAO-56 Penman-Monteith formula, hourly form, from the
station's own sensors: temperature, humidity, wind speed, radiation and the measured air pressure. The
Python scripts in [training/script](training/script) are the reference implementation; the C++ code on
the device must give the same numbers.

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
can switch the S3 on with TCA9555 P13 to get a forecast, and switch it off again. History for this: Q51.

## Link to the ESP32-C6

UART between the two chips:

| C6 | S3 |
|---|---|
| GPIO 6 (TX) | GPIO 18 (RX) |
| GPIO 7 (RX) | GPIO 17 (TX) |

The pins are as wired on the mainboard (`../../hardware/mainboard/README.md`). The wire protocol is **TBD**
(Q39). Keep the payload layout independent of the transport, as the C6 `protocol` component does (see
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

Open points of the module firmware: [Open Questions](../../doc/OpenQuestions.md#ai-module), Q38 to Q41, Q51.
