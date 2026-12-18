# AIUnit

Firmware project for **AIUnit**: an ESP32-S3 DevKitC-1 (N16R8: 16 MB flash, 8 MB
PSRAM). It is a separate ESP-IDF project (its own `CMakeLists.txt` and `sdkconfig`), not a component of
the CtrlUnit irrigation firmware in the repository root (`../../`).

## Role

CtrlUnit, the irrigation computer, asks this module how much to change a watering, and the module answers
from the weather. The module knows nothing about plants or lines.

* **Layer 3 of the water amount** ([Irrigation Plan](../../doc/IrrigationPlan.md#water-amount)): base
  program (1), weather adjustment by CtrlUnit from its live sensors and ET0 (2, reactive, works alone),
  prediction by this module (3, predictive). The CtrlUnit firmware is the same with or without the module.
* **What the module adds over layer 2:** it acts before a change of weather instead of the day after,
  looks up to 7 days ahead, gives a confidence (mean, spread, levels) and learns the site from its own
  history. On a calm day its answer is close to layer 2. Its answer replaces the layer 2 result (Q91).
* **A request** carries the date and time, the current sensor values and the part of the program the
  answer needs (for example the base time, the time to the next watering, the confidence level). The
  answer is the minutes to add or take away.
* **Heat events:** CtrlUnit also asks the module to check the weather for a heat event; a detected event
  starts the emergency watering of the lines that allow it ([Irrigation Plan](../../doc/IrrigationPlan.md#emergency-watering)).
* **The weather history belongs to CtrlUnit.** It keeps the 10-minute sensor history in a ring buffer in its
  flash. The module keeps a copy and asks CtrlUnit for the history when it starts or sees a gap, so it can be
  disconnected and connected again at any time.
* Inference always runs standalone on AIUnit. No external network and no weather forecast service.
* The module also drives the LCD2004 display.

## Engine and model bundle

The firmware is a **generic engine** that loads a **model bundle**: a set of data files, made outside this
repository. The firmware is the same whatever bundle it runs.

* **The model of the project is private:** its bundle, what is in it and how it is made are not in this
  repository.
* **Demo bundle:** two scripts in [training/scripts](training/scripts). Everything in them is invented;
  they say nothing about the real model. Their output is made when needed and is not committed:
  * [make_demo_data.py](training/scripts/make_demo_data.py) invents a sensor history for a made-up site
    (30-minute steps by default): day/night cycle, seasons, a few heat events, gaps.
  * [make_demo_bundle.py](training/scripts/make_demo_bundle.py) makes a bundle in the same format as a
    real one from that history: same input variables and outputs, a short generic input list, a made-up
    target, textbook FAO-56 formulas.
  ```bash
  python3 training/scripts/make_demo_data.py -o <history.psv> --years 3 --winter 8 18 --summer 22 31
  python3 training/scripts/make_demo_bundle.py <history.psv> -o <out_dir>   # needs numpy and the LightGBM Python module
  ```
* **Model update:** a new bundle is data, not new firmware, and its files always go together in one
  version. It reaches CtrlUnit by the same mechanism as an irrigation program, and CtrlUnit writes it to
  AIUnit, so AIUnit needs no connection of its own ([Self-update](../../README.md#self-update)). The binary
  format on AIUnit: Q38.
* **Why LightGBM:** the inputs are tabular sensor features, and boosted trees suit them. The trained
  trees are converted to a binary bundle (Q38), smaller and faster to load than text, so the engine walks
  them with compares and adds and needs no ML library on AIUnit. A bundle is a few MB, well inside the
  16 MB flash. Missing sensor values take a default branch learned in training, so no gap filling is
  needed.

## Power

| State | AIUnit |
|---|---|
| Mains on | On |
| Backup battery (24 V, later) | **Off** (with Wi-Fi) |
| Power cut, no backup battery | Off |

It is fed 5 V from the main box buck converter. It has no battery of its own: the lithium battery is
connected to CtrlUnit only. It is a mains-only feature, so the LCD is off with it.

**Later, backup battery mode (on demand):** when the system runs from the 24 V backup battery, CtrlUnit
can switch AIUnit on with TCA9555 P13 to get a forecast, and switch it off again. AIUnit gets the history
from CtrlUnit when it starts.

## Link to CtrlUnit

UART between the two chips:

| ESP32-C6 (CtrlUnit) | ESP32-S3 (AIUnit) |
|---|---|
| GPIO 6 (TX) | GPIO 18 (RX) |
| GPIO 7 (RX) | GPIO 17 (TX) |

The pins are as wired on the mainboard (`../../hardware/mainboard/README.md`). CtrlUnit asks and AIUnit
answers (section "Role"); AIUnit asks CtrlUnit for the history. The payload layout is independent of the
transport, as in the CtrlUnit `protocol` component (see `../../doc/stractures.md`).

### Protocol (revision 1)

**Link:** UART1 on the ESP32-S3, TX GPIO 17, RX GPIO 18, 250000 baud, 8N1.

**Frame:** a sync byte (0x7E), the header, the payload, and a CRC32 over the header and the payload. The
payload size is in the header (`length`). A frame with a bad CRC32, an unknown type or a wrong length is
dropped, and the receiver waits for the next sync byte.

**Answers:** every message gets an answer, at least an empty Ok. Each side has one open request at a time.
The asker waits 500 ms for the answer and sends the message again up to 3 times; after that CtrlUnit works as
if AIUnit is not there.

**Header (8 bytes):**

| Field | Meaning |
|---|---|
| revision | Protocol revision, 1 here. |
| type | Message type. |
| seq | Request id. The answer carries the same seq. |
| flags | Bit 0: unexpected event. Bits 1-7: status of an answer (Ok, Error, revision mismatch). |
| length | Size of the payload in bytes (0 = no payload). |
| count | Number of records in the payload (telemetry message), 0 otherwise. |

On a revision mismatch AIUnit does not process the message and answers with the status "revision mismatch";
the revision in the answer's header is its own. Any change of a message layout or meaning, or a new message
type, raises the revision.

**AIUnit is stateless.** Each request carries all it needs. AIUnit keeps only data (telemetry records, log,
bundles), no event state.

**Unexpected event:** every answer of AIUnit carries the event bit (yes/no). CtrlUnit sends the previous
answer back in every request as the same bit. AIUnit decides when an event starts and ends; CtrlUnit only
carries the bit.

**Messages** (names are placeholders, set later):

| Message | Direction | When | Content | Answer |
|---|---|---|---|---|
| Ping | both | any time | none | liveness only |
| What's up | C6 → S3 | every hour | telemetry record | event bit (yes/no) |
| Watering | C6 → S3 | at a planned watering, and during an unexpected event at the "ask again" time of the line | line id, planned minutes (0 = no watering planned now), time and minutes of the last watering, time to the next watering, dry threshold, confidence level, telemetry record | delta minutes (signed), ask again (minutes), event bit (yes/no) |
| History length | C6 → S3 | any time | none | minutes of telemetry the active bundle needs (0 = no bundle) |
| Telemetry | C6 → S3 | every N minutes (default 10), and as the answer to a telemetry range | records (their number is `count`) | Ok |
| Telemetry range | S3 → C6 | after a gap | time from, time to | telemetry records, possibly none |
| Log entry | C6 → S3 | any time | time, severity (info, warning, error), text | Ok |
| Bundle begin / chunk / end / abort | C6 → S3 | model update | begin: version, total size, CRC32 of the bundle; chunk: offset, data (the size follows from `length`) | begin and chunk: next offset; end: Ok after the CRC32 check; abort: Ok |

**Watering answer:** CtrlUnit computes planned + delta. A result of 0 or less means no watering. When planned
is 0 (unexpected event, no watering planned now), the result is capped at the line's emergency program amount. The
skip window and the covering rule stay in CtrlUnit (`../../doc/IrrigationPlan.md`, Emergency watering).

**Telemetry record:**

```C++
// sizeof(float) == sizeof(uint32_t)
#pragma pack(push, 4)
typedef struct {
    uint32_t time;               // UTC seconds
    uint32_t valid;              // bit n = sensor field n holds a measured value
    float    air_temperature;
    float    air_humidity;
    float    air_pressure;
    float    water_pressure;
    float    soil_temperature;
    float    solar_level;
    float    wind_speed;
    float    board_temperature;
} TelemetryRecord;               // 40 bytes, little-endian, IEEE-754 float
#pragma pack(pop)
```

A field whose mask bit is 0 is ignored. AIUnit fills no missing value and no gap. Every record, live or from a
range answer, is stored in time order; when it sees a gap, AIUnit may ask for that range.

**Bundle update:** CtrlUnit does not store the whole bundle; it passes each chunk on as it comes in. AIUnit
writes the chunks into the inactive bundle slot, checks the CRC32 at the end, and only then switches to it. A
transfer that stops can resume from the next offset AIUnit gives.

**Log:** CtrlUnit sends ready-made text, at most 60 printable ASCII characters without `\` and `~` (the LCD
character ROM is A00). When AIUnit is off, CtrlUnit keeps a small queue in RAM and sends it when AIUnit answers
again; when the queue is full, info entries go first. When AIUnit is not fitted, CtrlUnit sends no log entries.
When AIUnit does not answer, CtrlUnit works as if AIUnit is not there, and warns if it should be fitted.

**AIUnit flash:**

| Partition | Content |
|---|---|
| `bundle_a`, `bundle_b` | Model bundle, two slots. |
| `telemetry` | Telemetry records, ring buffer, up to 30 days; AIUnit keeps what the active bundle needs. |
| `log` | Log entries, ring buffer; entries older than 30 days, or the oldest when full, are removed. |

**Display:** view only. The first screen is the log. One entry per screen: line 1 time and severity, lines 2-4
the text. UP/DOWN scroll; OK wakes the display.

## LCD2004

I2C backpack on the ESP32-S3's own I2C bus, not the ESP32-C6 sensor bus. ESP32-S3 pins, as wired on the mainboard:

| Function | ESP32-S3 GPIO |
|---|---|
| I2C SDA | 8 |
| I2C SCL | 9 |
| Key panel (4 keys on a resistor ladder, ADC1 channel 3) | 4 |

The LCD has no power switch of its own: it is fed from the switched 5 V line, together with AIUnit.
GPIO 5 to 7 are free.

The display wakes on the WAKE/OK key and switches off after N minutes. The pins avoid the ESP32-S3 strapping pins
0/3/45/46, the USB pins 19/20 and the octal-PSRAM pins 35-37 on N16R8 boards.

## Project setup

* Target: `esp32s3`, ESP-IDF v6.1, C++20, exceptions and RTTI off (same conventions as the CtrlUnit project).
* The project skeleton is in `main/`.

```bash
. ~/esp/esp-idf/export.sh
idf.py set-target esp32s3
idf.py build
idf.py -p <PORT> flash monitor
```

## Open items

Open points of the module firmware: [Open Questions](../../doc/OpenQuestions.md#aiunit), Q38, Q39, Q41.
