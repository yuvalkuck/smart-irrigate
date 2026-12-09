# Open Questions

[← Back to the main README](../README.md)

Every design point that is not decided lives here, and only here. The design documents hold only what
is decided. When a question is answered, the answer moves into the right document and the question is
removed from this file.

Each question carries a proposal. A proposal is not a decision.

## Contents

* [Water amount](#water-amount)
* [Line parameters](#line-parameters)
* [Water pressure and line calibration](#water-pressure-and-line-calibration)
* [Emergency watering](#emergency-watering)
* [Suspend and resume](#suspend-and-resume)
* [Clock](#clock)
* [Settings](#settings)
* [Hardware](#hardware)
* [Platform Sensors](#platform-sensors)
* [AI module](#ai-module)
* [Data](#data)
* [Fleet](#fleet)

## Water amount

| ID | Question | Proposal |
|---|---|---|
| Q1 | How is the baseline run time scaled by ET0? | `run time = baseline × ET0 now (or forecast) / ET0 reference`, where the ET0 reference is taken when the user sets the program, with a minimum and maximum factor. |
| Q2 | Which plant coefficient tables (Ministry of Agriculture / Shaham, FAO-56 where Israel has none), and how is the coefficient corrected for the area and for climate change? | Not a decision. Correction from the system's own data or the area soil moisture sensor. |
| Q3 | Which site values does the ET0 formula use, and where are they set? | Latitude and elevation, set once per site (see Q22). |

## Line parameters

| ID | Question | Proposal |
|---|---|---|
| Q4 | Besides the setup inputs, is a sensitivity category needed per line? | Not a decision. Derive it from the plant: sensitive (vegetables, lawn), normal, tolerant (trees, succulents). |
| Q5 | Besides dripper type, flow and drippers per plant, is the minimum pressure for full flow given per line? | Yes, for non-compensating drippers. |
| Q6 | Where and how are the new per-line fields stored? | In the `config` partition, protocol revision 2. Binary layout decided in `doc/stractures.md` and `configuration.h` together. |

## Water pressure and line calibration

| ID | Question | Proposal |
|---|---|---|
| Q7 | How is low (not zero) pressure handled during a run? | Pressure-compensating drippers: count the run time only above the line's minimum pressure, and extend the run until it is reached. Non-compensating drippers: weight the time by √(P / P nominal). Always within the maximum open time. |
| Q8 | How much is added when a "not done" event finally runs? | Extra time in proportion to the ET0 accumulated while it was deferred. |
| Q9 | How is a line signature measured? | All valves closed, read the static pressure. Open one line alone, wait until stable, read again. The drop is the signature. The signature is the median of many measurements. |
| Q10 | When does calibration run? | At installation, then on a schedule, at night. Every normal single-line watering also gives a measurement. |
| Q11 | How are the readings interpreted? | Current but no drop: hydraulic fault. No current: electrical fault. Drop much larger than the signature: leak. One signature changes and stays: line changed or clogged. All signatures smaller together: filter clogging (sensor before the filter). Pressure falls with all valves closed: garden tap or leak. |
| Q12 | How is external use (a garden tap on the same line) filtered out in the background? | Measure only the step at the moment a valve opens or closes. Drop the sample if the static pressure is not stable. An alert needs the same pattern over several waterings. |
| Q13 | How is the valve current measured on the common 24 VAC line? | A shunt or a current transformer to ADS1115 #1 AIN3. |

## Emergency watering

| ID | Question | Proposal |
|---|---|---|
| Q14 | How are manual and automatic emergency events told apart? | A source field (manual, auto) on the emergency event. |
| Q15 | What starts an automatic emergency event? | The ET0 accumulated (forecast) until the next scheduled watering exceeds the ET0 of one baseline cycle by more than a margin set by the line's sensitivity (Q4). |
| Q16 | What limits apply? | Automatic: caps per day and per week per line, cancelled if a manual event ran recently. Manual: no caps, but the pressure checks and the maximum open time apply. Short top-up, early in the morning. |

## Suspend and resume

| ID | Question | Proposal |
|---|---|---|
| Q17 | Which conditions resume automatically, besides time and temperature? | Accumulated ET0 since the suspend exceeds one baseline cycle; heat forecast for sensitive lines; area soil moisture reads dry; a maximum number of suspend days. Each one can be switched off. |
| Q18 | What happens to the water balance at suspend and resume? | Reset at the start of the suspend (the ground is wet). No catch-up after the resume. |
| Q19 | Area soil moisture sensor: wet and dry thresholds, and how long irrigation is delayed after rain? | Separate wet and dry thresholds; irrigation resumes when the soil reads dry. |

## Clock

| ID | Question | Proposal |
|---|---|---|
| Q20 | What happens when there is no valid time (after a power loss with no sync, and the flash option off)? | No scheduled watering until the time is synchronised; manual commands still work; an alert is sent when possible. |
| Q21 | Is the hourly time save to flash on or off by default? | Off. |
| Q53 | SNTP (already in the design) reaches time servers outside the system. Is it kept under the "no external network" rule? | Keep it: it only reads the time and sends no data. A server on the local network is an option. |

## Settings

| ID | Question | Proposal |
|---|---|---|
| Q22 | Where does each new setting live? | `ENABLE_HW` mask: what hardware is fitted. `ENABLE_SW` mask: which features run. `setup` NVS keys: site values. `config` partition: how the lines are watered. Learned state (signatures, ET0 reference, deferred events): its own NVS namespace. |
| Q23 | New `HardwareEnable` bits? | 0x800 `SensorWindDirection`, 0x1000 `SensorSoilMoisture`, 0x2000 `ValveCurrent`, 0x4000 `FlowMeter`, 0x8000 `PressureAfterFilter`. |
| Q24 | New `SoftwareEnable` bits? | 0x02 `AutoEmergency`, 0x04 `AutoResume`, 0x08 `LineCalibration`, 0x10 `StrictTime` (ON: no schedule without a valid time). Each named so that ON is the safe value, because all bits start ON. |
| Q25 | New site keys? | `LATITUDE`, `ELEVATION`, `WIND_NORTH_OFFSET`, in a new `site` section of `mod_types.yaml`. |

## Hardware

| ID | Question | Proposal |
|---|---|---|
| Q26 | Which C6 pin for the optional flow meter? | GPIO 2 or 3 (both free), counted by the PCNT peripheral. |
| Q27 | Is a spare AUX input added to the Platform Sensors? | One protected input on a free ADC pin from J3, for a future sensor. |
| Q28 | Which J3 pin is the wind direction input? | A free ADC-capable pin (PA6 or PA7, to check in the datasheet). |
| Q29 | AS5600 output mode? | Analog, reduced range (10–90 % VDD), burned once into OTP, so a rail value means "disconnected". DIR to GND. |
| Q49 | Pull-up value for the disconnect detection on analog inputs? | 1 MΩ to 3.3 V, after any divider. |
| Q50 | Which soil moisture sensor type? | Capacitive (a resistive probe corrodes in the soil). |

## Platform Sensors

| ID | Question | Proposal |
|---|---|---|
| Q30 | How does a board return to "unaddressed"? | An input held at boot. |
| Q31 | Where does the wind direction go in the Modbus map? | The planned `Wind` slot or a new register, angle in 0.1° after the north offset, or "invalid". |

## AI module

| ID | Question | Proposal |
|---|---|---|
| Q32 | Besides the ET0 forecasts (short and long models), what else does the S3 output? | A heat (hamsin) risk, each value with a confidence. |
| Q33 | Does the S3 ever change the irrigation configuration, or only send values to the C6? | Only send values; the C6 decides. |
| Q35 | Which input features? | Pressure change over 3, 12, 24 h; dew point depression; humidity trend; solar; wind speed; wind direction (sin/cos, hours of east wind); 7-day trends; hour of day; day of year. |
| Q36 | How is the model validated? | Leave one whole year (or season) out. |
| Q37 | How is climate change handled? | Retrain on a schedule with a rolling window (latest 5 years), weight recent years more, compare the forecast with the actual ET0 every month. |
| Q38 | How is the model stored and updated on the S3? | As data in its own flash partition (version header, CRC), read by a small interpreter, with a default model built into the firmware. |
| Q39 | C6 ↔ S3 messages? | `frame`, `history`, `infer` (C6 → S3), `forecast` (S3 → C6). |
| Q40 | How much history does the S3 keep? | 72 h to 30 days in flash. (The short model runs once a day.) |
| Q41 | What does the S3 answer when the history is too short? | "Unknown"; the C6 uses today's ET0. |
| Q51 | On the backup battery, who keeps the history the S3 needs? | The C6 keeps a 72 h ring buffer (about 3 KB) and sends it with `history` after it switches the S3 on. |
| Q42 | Trainer layout and commands? | `components/features` shared with the firmware, `trainer/` host project, `data/` outside git. Commands `features`, `train`, `export`. |
| Q56 | How is soil temperature obtained for training? | Not a decision. IMS Beit Dagan has no soil temperature. Open. |
| Q57 | How does the S3 run a LightGBM model? LightGBM has no MCU inference. | Not a decision. Convert the trees to C/C++, or write a small tree evaluator over `model.txt`. |
| Q58 | Do the training scripts stay in Python (a one-time data step) or move to C++? | Not a decision. Open. |
| Q59 | How is an unusual event defined in the history? | Not a decision. A fixed rule (for example temperature up X °C in Y hours, humidity down, east wind), or any large gap between the actual conditions and the daily prediction. |
| Q60 | Is predicting the start of an event and predicting how it develops one model or two? Is it the same model as the daily prediction? | Not a decision. Open. |
| Q61 | When is extra water given during the day? | Not a decision. Predicted event: more water in the morning watering. Caught during the day: in the evening, after the peak. At noon only on a hard trigger (very high temperature with very low humidity, or the line's sensitivity, Q4). |
| Q62 | What limits the extra water? | Not a decision. A daily cap per line, a minimum gap between waterings, the area soil moisture sensor as a stop. Few waterings a day, each long enough to reach the lower soil layers. |
| Q63 | A tree model (LightGBM) cannot predict beyond what it saw in training. How does it handle a year hotter than all 10 years? | Not a decision. Predict the change compared with the background, or add a linear trend part (LightGBM `linear_tree`, or a yearly trend line on top). |
| Q64 | 10 years may hold only a few dozen real events. Is that enough to learn how events develop? | Not a decision. Open. |
| Q65 | Rainy and dry winters come in waves. 10 years at one station is too few to predict them. Are they used as context, and where does the device get the rain value (no rain sensor)? | Not a decision. Use "last winter's rain compared with the average" as context, from the IMS file or the user, or leave it out. |
| Q66 | Does the event logic work in both directions (a sudden cool-down takes water away from the next watering)? | Not a decision. Open. |
| Q67 | Who acts on an event when the S3 is off (backup battery)? | Not a decision. A rule on the C6 that works without the S3. |
| Q68 | Is frost in scope? If yes: what action (water the day before, skip the early morning watering, alert only), an output for a fan or relay, and does night data come back into training? | Not a decision. Drip helps only a little against frost. Fans work on calm, clear nights. Frost is a night event, but training now uses only the day. |
| Q69 | Is the line coefficient one multiplier on the amount, or also a maximum per watering? (Sandy soil and a pot let water pass below the roots, so they may need shorter, more frequent waterings.) | Not a decision. Open. |
| Q70 | Rain model on the device: what does it output (rain yes/no, rough amount), and when does it hold a watering? | Not a decision. Open. |
| Q71 | Installation outside Israel: where does the training data come from, and is a model built per region? | Not a decision. Open (lower priority). |
| Q72 | At what time does the daily check run? | Not a decision. Before the first watering of the day. |
| Q73 | Is the evaporation sum over the full 24 hours, or over the day only (training now uses sunrise to sunset)? | Not a decision. Full 24 hours, as FAO-56 daily ET0; night evaporation is small but not zero. |

## Data

| ID | Question | Proposal |
|---|---|---|
| Q44 | Is the station calibrated against the IMS data? | Run side by side for a few weeks; map the solar panel value to W/m². |
| Q45 | Is telemetry stored on the central server for training? | A subscriber that stores telemetry and events. |
| Q52 | Without a network the data is collected by phone (Android app) near the computer, about every two weeks. Where does the C6 keep it between visits? | An internal flash partition (about 6 KB per day). |

## Fleet

| ID | Question | Proposal |
|---|---|---|
| Q46 | Is training done centrally on all sites' data? | Yes, with site features, later a per-site fine tune. |
| Q47 | Are models pushed from the server? | Over MQTT, C6 passes it to the S3. |
| Q48 | Do sites warn each other? | A site that sees a hamsin first passes it to the others through the server. |
