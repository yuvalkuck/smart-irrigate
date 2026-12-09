# AI Platform

Firmware project for the **companion AI module**, an ESP32-S3 DevKitC-1. It is a separate ESP-IDF
project (its own CLion project, its own `CMakeLists.txt`, `sdkconfig` and `partitions.csv`), not a
component of the ESP32-C6 irrigation firmware in the repository root (`../../`).

## Role

The ESP32-C6 irrigation computer streams the microclimate and water-supply data to this module. The
module runs local AI/ML inference on it and adapts the irrigation configuration to observed and
forecast weather conditions, so the system can prepare the plants for what is coming (for example a
hamsin). Exact outputs: Q32. How the C6 applies them: Q33 ([Open Questions](../../doc/OpenQuestions.md)).

* Inference always runs standalone on the ESP32-S3. It does not need the central server.
* No external network and no weather forecast service: the forecast comes only from the model and the
  collected data.
* The model is trained offline on an external server, from telemetry collected by the station plus
  historical data from the Israel Meteorological Service, downloaded by hand as files. The trained model
  is pushed down to the ESP32-S3.
* The module also drives the LCD2004 display.

## Models

The models forecast the evaporation (ET0) that the water amount is built on
([Irrigation Plan](../../doc/IrrigationPlan.md#water-amount)).

| Model | Forecast | Accuracy |
|---|---|---|
| Short | Sum of ET0 for the next 24 hours | Accurate |
| Long | Sum of ET0 until the next watering of a line, up to 7 days. The horizon is an input, so one model covers every watering interval. | Less accurate |

* The time to the next watering is not fixed: it depends on what each line waters.
* **The models forecast a change, not a value:** forecast = today's ET0 + change. Today's ET0 is
  calculated with the Penman-Monteith formula, which has no ceiling. A tree model cannot forecast beyond
  the values it saw in training, so a day hotter than all the training years is carried by today's value.
* **Yearly trend line:** the warming from year to year is calculated apart and added on top of the
  forecast. It is an experiment: today's value may already hold the warming, so it is kept only if it
  makes the forecast better.
* **Daily check.** Once a day the short model runs on the S3 and checks the earlier decisions. It is a
  short run and can change them. The evaporation of the days that passed is not forecast: it is
  calculated from the sensors, and the difference from the forecast corrects the next watering.
* **Hourly forecast for today:** only when the readings show that something bad is coming soon (see Events).

### Events

* **An event is abnormal evaporation:** a large gap between the evaporation calculated from the sensors
  and what the short model forecast. One definition covers hamsin, rain, a cold front and others. Frost
  hardly changes the evaporation, so it is handled apart (Q68).
* **Two levels:**
  * **Event detection:** one for the whole system, because the weather is the same for all lines. How
    abnormal is abnormal: Q75.
  * **Decision to act:** per line. It depends on whether the extra evaporation until the line's next
    watering is a danger for its plants (plant, watering interval, soil, pot). A plant watered every few
    hours reacts to a short event; a tree watered once a week only to a long one. How: [Irrigation Plan](../../doc/IrrigationPlan.md#water-amount).
* **The same definition is used twice:**
  * On the PC, in training: the short model runs over the history, only on years it was not trained on,
    and every day with a large gap is marked as an event. The events teach the event model how an event
    starts and develops.
  * On the device, every day: the sensor readings are compared with the short model's forecast. A large
    gap means an event is happening now.
* **Event models, in stages:**
  1. No extra model: during an event the short model runs every hour with the latest readings. Tested
     on the past events first.
  2. If it under-estimates the events (it is trained on all days, and events are rare), add a
     development model, trained only on event days: the extra evaporation in the coming hours.
  3. Last, and only if it proves useful: a model for the start of an event (warning of hours only).
* Space on the S3 (N16R8: 16 MB flash, 8 MB PSRAM) is not expected to limit the number of models: a tree
  model is usually tens to hundreds of KB.
* Order of work: short model, then finding the events in the history, then the event models.
* **How many years:** start with the 10 years already downloaded. Once the short model works, count the
  events it finds, and only then decide whether more years are needed. (The WMO uses 30 years for a
  climate normal, but older years come from a cooler climate.)
* **Running on the S3:** LightGBM itself does not run on the S3. A small tree evaluator in C++ reads the
  model file from flash and sums the leaves of the trees.
* **New model:** a new model file, not new firmware. It reaches the C6 by the same mechanism as an
  irrigation program (the structure supports different data types), and the C6 writes it to the S3, so
  the S3 needs no connection of its own ([Self-update](../../README.md#self-update)). Storage format on
  the S3: Q38.
* The inputs must be calculated exactly the same way on the PC and on the S3 (Q42).
* Longer intervals than 7 days: built on request.
* Installation outside Israel: the model has to be built for the region it forecasts (Q71).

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

## Training

* Training runs on a Debian PC (12 cores). The training itself runs in C++; a Python wrapper is fine.
* Engine: LightGBM, run as its C++ CLI from the Python scripts in [training](training).
* Data: IMS history files, downloaded by hand, plus the station's own telemetry.
* IMS 10-minute data, 10 years, station Beit Dagan. IMS gives the weather station and the radiation station ("בית דגן קרינה") in one
  file, one below the other; the scripts join them into one table by UTC time.
* Time is UTC inside the system. The user sees the local time of the country.
* Training uses the full 24 hours, night included: evaporation goes on at night too (for example in the
  desert). At night the radiation values are set to 0.
* The historical data is taken from the Israel Meteorological Service (IMS). It is IMS property and is not
  published in this project. The training scripts ([training](training)) read the CSV files from a path given
  at run time.
* Climate change must be taken into account (Q37).
* Features, validation, storage on the S3 and the trainer layout: Q35 to Q42, Q56 to Q58, Q72.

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

All open points are in [Open Questions](../../doc/OpenQuestions.md#ai-module): Q32 to Q48, Q51.
