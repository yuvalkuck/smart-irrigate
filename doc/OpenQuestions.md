# Open Questions

[← Back to the main README](../README.md)

Design points of the firmware and the hardware that are not decided yet. Each question carries a
proposal. A proposal is not a decision. When a question is answered, the answer moves into the right
document and the question is removed from this file.

The IDs are kept stable, so there are gaps: questions about the water decision and the AI training are
not part of this repository.

## Contents

* [Line parameters](#line-parameters)
* [Water pressure and line calibration](#water-pressure-and-line-calibration)
* [Emergency watering](#emergency-watering)
* [Suspend and resume](#suspend-and-resume)
* [Clock](#clock)
* [Settings](#settings)
* [Hardware](#hardware)
* [Platform Sensors](#platform-sensors)
* [Weather adjustment](#weather-adjustment)
* [AIUnit](#aiunit)
* [Data](#data)

## Line parameters

| ID | Question | Proposal |
|---|---|---|
| Q5 | Besides dripper type, flow and drippers per plant, is the minimum pressure for full flow given per line? | Yes, for non-compensating drippers. |
| Q6 | Where and how are the new per-line fields stored? | In the `config` partition, protocol revision 2. Binary layout decided in `doc/stractures.md` and `configuration.h` together. |

## Water pressure and line calibration

| ID | Question | Proposal |
|---|---|---|
| Q7 | How is low (not zero) pressure handled during a run? | Pressure-compensating drippers: count the run time only above the line's minimum pressure, and extend the run until it is reached. Non-compensating drippers: weight the time by √(P / P nominal). Always within the maximum open time. |
| Q9 | How is a line signature measured? | All valves closed, read the static pressure. Open one line alone, wait until stable, read again. The drop is the signature. The signature is the median of many measurements. |
| Q10 | When does calibration run? | At installation, then on a schedule, at night. Every normal single-line watering also gives a measurement. |
| Q11 | How are the readings interpreted? | Current but no drop: hydraulic fault. No current: electrical fault. Drop much larger than the signature: leak. One signature changes and stays: line changed or clogged. All signatures smaller together: filter clogging (sensor before the filter). Pressure falls with all valves closed: garden tap or leak. |
| Q12 | How is external use (a garden tap on the same line) filtered out in the background? | Measure only the step at the moment a valve opens or closes. Drop the sample if the static pressure is not stable. An alert needs the same pattern over several waterings. |
| Q13 | How is the valve current measured on the common 24 VAC line? | A shunt or a current transformer to ADS1115 #1 AIN3. |

## Emergency watering

| ID | Question | Proposal |
|---|---|---|
| Q14 | How are manual and automatic emergency events told apart? | A source field (manual, auto) on the emergency event. |
| Q16 | What limits apply to emergency watering, besides the skip window and the covering rule? | Automatic: caps per day and per week per line, cancelled if a manual event ran recently. Manual: no caps, but the pressure checks and the maximum open time apply. |

## Suspend and resume

| ID | Question | Proposal |
|---|---|---|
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
| Q22 | Where does each new setting live? | `ENABLE_HW` mask: what hardware is fitted. `ENABLE_SW` mask: which features run. `setup` NVS keys: site values. `config` partition: how the lines are watered. Learned state (signatures, deferred events): its own NVS namespace. |
| Q23 | New `HardwareEnable` bits? | 0x800 `SensorWindDirection`, 0x1000 `SensorSoilMoisture`, 0x2000 `ValveCurrent`, 0x4000 `FlowMeter`, 0x8000 `PressureAfterFilter`. |
| Q24 | New `SoftwareEnable` bits? | 0x02 `AutoEmergency`, 0x04 `AutoResume`, 0x08 `LineCalibration`, 0x10 `StrictTime` (ON: no schedule without a valid time). Each named so that ON is the safe value, because all bits start ON. |
| Q25 | New site keys? | `LATITUDE`, `ELEVATION`, `WIND_NORTH_OFFSET`, in a new `site` section of `mod_types.yaml`. |
| Q76 | How does a firmware image reach each unit (no external network)? | Not a decision. The same paths as an irrigation program (Android app, central server over MQTT); CtrlUnit passes AIUnit's image on. |
| Q89 | Ranges of the user levels (advanced, full control) per setting? | Not a decision. Confidence level: 60–90 % / 50–99 %. Skip window: 2–8 h / 0–24 h. Sensitivity: 0.5–1.0 / 0–1.5. Manual addition: ±20 % / any. Weather adjustment: 50–100 % / 0–150 %, or off. |
| Q77 | Which CtrlUnit module? (OTA needs two app slots; the weather history needs flash.) | ESP32-C6-WROOM-1-N16 (16 MB flash, the same pins as N4/N8): two OTA slots and the history fit; no external flash. |

## Hardware

| ID | Question | Proposal |
|---|---|---|
| Q26 | Which ESP32-C6 pin for the optional flow meter? | GPIO 2 or 3 (both free), counted by the PCNT peripheral. |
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

## Weather adjustment

| ID | Question | Proposal |
|---|---|---|
| Q90 | Layer 2 when a sensor it needs (wind, radiation, ...) is missing or broken? | Open: 100 % of the base program, or the last valid percentage. |
| Q91 | How does the AIUnit answer combine with the layer 2 percentage? | Decided: it replaces the layer 2 result (otherwise it could not save water). |
| Q92 | Who sets the 12 monthly reference ET0 values? | Decided: the user. The app suggests a plan; a novice user takes it, an advanced user can change it. |

## AIUnit

| ID | Question | Proposal |
|---|---|---|
| Q38 | The binary format of the model bundle on AIUnit? | Built from the text bundle (format v1) by a public converter, in its own flash partition, with a demo bundle built into the firmware. The bundle files always go together in one version. |
| Q39 | CtrlUnit ↔ AIUnit wire format? | Decided: CtrlUnit asks (an addition request, a heat event check) and AIUnit answers; AIUnit asks CtrlUnit for the history when it starts or sees a gap. Open: the message layout, independent of the transport. |
| Q41 | What does AIUnit answer when the history is too short? | "Unknown"; CtrlUnit uses layers 1 and 2 only. |

## Data

| ID | Question | Proposal |
|---|---|---|
| Q45 | Is telemetry stored on the central server for training? | A subscriber that stores telemetry and events. |
