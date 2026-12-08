# AI Platform

Firmware project for the **companion AI module**, an ESP32-S3 DevKitC-1. It is a separate ESP-IDF
project (its own CLion project, its own `CMakeLists.txt`, `sdkconfig` and `partitions.csv`), not a
component of the ESP32-C6 irrigation firmware in the repository root (`../../`).

## Role

The ESP32-C6 irrigation computer streams the microclimate and water-supply data to this module. The
module runs local AI/ML inference on it and forecasts the coming water demand: ET0 for the next 24, 48
and 72 hours, and the heat (hamsin / sharav) risk. It sends these values to the C6, with a confidence
for each. The C6 decides how to apply them; this module never writes the irrigation configuration.
How the C6 uses these values: [Irrigation Plan](../../doc/IrrigationPlan.md).

* Inference always runs standalone on the ESP32-S3. It does not need the central server.
* No external weather forecast is used. Live input is the station's own data only.
* The model is trained offline on an external server, from telemetry collected by the station plus free
  historical data from existing meteorological services. The trained model is pushed down to the
  ESP32-S3.
* The module also drives the LCD2004 display.

## Power

| State | S3 |
|---|---|
| Mains on | On |
| Backup battery (24 V, later) | **Off** (with Wi-Fi) |
| Power cut, no backup battery | Off |

It is fed 5 V from the main box buck converter. It has no battery of its own: the lithium battery is
connected to the C6 only. It is a mains-only feature, so the LCD is off with it.

**Later, backup battery mode (on demand):** when the system runs from the 24 V backup battery, the C6
switches the S3 on with TCA9555 P13, sends `history` and `infer`, gets the forecast and switches it off.
Wi-Fi stays off. The C6 keeps its own 72 h history for this, because the S3 is off on the backup battery. Energy per forecast: about 100 mA for a few seconds.

## Link to the ESP32-C6

UART between the two chips:

| C6 | S3 |
|---|---|
| GPIO 6 (TX) | GPIO 18 (RX) |
| GPIO 7 (RX) | GPIO 17 (TX) |

The pins are as wired on the mainboard (`../../hardware/mainboard/README.md`). Keep the payload layout
independent of the transport, as the C6 `protocol` component does (see `../../doc/stractures.md`).

Messages (binary layout **TBD**):

| Message | Direction | Content |
|---|---|---|
| `frame` | C6 → S3 | One sample: time, air temperature, humidity, pressure, wind speed, wind direction, solar, soil temperature. |
| `history` | C6 → S3 | A block of past frames (after an S3 power-up). |
| `infer` | C6 → S3 | Ask for a forecast now. |
| `forecast` | S3 → C6 | ET0 for the next 24, 48 and 72 h, heat risk, suggested adjust factor, a confidence per value, model version. "Unknown" when the history is too short. |

The S3 never writes the irrigation configuration. It sends values; the C6 applies them within its limits.

## Data

| Source | Use |
|---|---|
| IMS (Israel Meteorological Service) API | Training. 5+ years of 10-minute data from the nearest station: temperature, humidity, pressure, wind speed, wind direction, solar radiation. Needs an API token. |
| Station telemetry (MQTT, stored on the server) | Calibration, then training together with the IMS data. |

No external weather forecast is used, in training or live.

**Station calibration:** run the station next to the IMS data for a few weeks. Map the solar panel value
to W/m². Check the pressure, temperature, humidity and wind offsets. The model is trained on IMS units, so
the C6 sends calibrated values.

## Training

| Item | Decision |
|---|---|
| Features (hourly) | Pressure change over 3, 12 and 24 h; dew point depression (T − Td); humidity trend over 6–12 h; solar; wind speed; wind direction as sin/cos, speed-weighted hourly average; hours of east wind in the last 24 h; 7-day trends; hour of day; day of year (light use). No "year" feature. |
| Targets | ET0 sum for the next 24, 48 and 72 h (computed with FAO-56 from the following days of the history); heat / hamsin risk for the next 24–48 h. |
| Model | LightGBM (C++ core). Compare with XGBoost and CatBoost later. |
| Validation | Leave one whole year (or season) out. |
| Search | Long hyperparameter search (Optuna or a C++ random search) on all cores. |
| Confidence | Each output carries a confidence. Expect good results at 24 h, weaker at 72 h. |
| Wind direction | Train with and without it, and record the gain. |
| Climate change | Retrain on a schedule with a rolling window (latest 5 years), weight recent years more. Compare the forecast with the actual ET0 every month; a growing error triggers a retrain. |

## Building the model

**Planned, not implemented.** The trainer is a host tool, not part of the ESP-IDF build.

Layout:

```
platform/ai/
├── components/features/   shared C++ feature code, used by the firmware and by the trainer
├── trainer/               host CMake project (Debian): fetch, features, train, export
├── data/                  downloaded and generated data, not in git
└── main/                  S3 firmware
```

The feature code is shared so that training and the device compute exactly the same features.

Prerequisites (Debian 13):

```bash
sudo apt install build-essential cmake git libcurl4-openssl-dev nlohmann-json3-dev libomp-dev
# LightGBM from source, with OpenMP for all cores
git clone --recursive https://github.com/microsoft/LightGBM && cd LightGBM
cmake -B build -S . -DUSE_OPENMP=ON && cmake --build build -j && sudo cmake --install build
# optional, for the Optuna search
python3 -m venv ~/venv/ai && ~/venv/ai/bin/pip install optuna lightgbm
```

Build and run (command names are a proposal):

```bash
export IMS_API_TOKEN=<token>
cmake -S platform/ai/trainer -B build/trainer && cmake --build build/trainer -j
build/trainer/trainer fetch    --station <id> --from 2020-01-01      # IMS history to data/
build/trainer/trainer features                                       # hourly features and targets
build/trainer/trainer train    --search 2000 --threads 12            # search, validation report
build/trainer/trainer export   --out data/model.bin                  # trees as data, header + CRC
```

Deploy:

* **Default model:** `data/model.bin` is copied into the firmware and built in.
* **Update without a firmware build:** write it to the `model` partition, for example
  `parttool.py write_partition --partition-name model --input data/model.bin`, or push it from the
  server over MQTT (C6 → S3).

## Firmware design

| Item | Detail |
|---|---|
| History | Ring buffer of 72 h to 30 days in the S3 flash. |
| Inference | Every hour, and on `infer`. Features from `components/features`, model from the `model` partition. |
| Model partition | Version header and CRC. A bad or missing model → the built-in default model. |
| Model format | Trees as data, read by a small interpreter. Size: a few KB to a few hundred KB; the N16R8 has room. |
| Not enough history | After a power cut the pressure trends are missing. The S3 answers "unknown" and the C6 uses today's ET0. |

## Fleet

With the central server:

| Item | Detail |
|---|---|
| Central training | On all sites' data, with site features (distance to the sea, elevation). Later a per-site fine tune. |
| Model push | The server sends a new model over MQTT. The C6 passes it to the S3. No firmware rebuild. |
| Cross-site warning | A site to the east sees a hamsin first. The server passes it to the other sites as an extra input. |
| Sensor check | A site far from its neighbours points to a bad sensor. |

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
* Create the project in CLion with its own ESP-IDF toolchain profile:

```bash
. ~/esp/esp-idf/export.sh
idf.py set-target esp32s3
idf.py build
idf.py -p <PORT> flash monitor
```

The CLion project is not created yet; this directory only holds the design notes.

## Open items

* Binary layout of the UART messages.
* Binary layout of the model file, and the `model` partition size.
* Final feature list, after the first training results.
