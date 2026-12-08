# Irrigation Plan

[← Back to the main README](../README.md)

**Status:** plan. Nothing in this file is implemented yet, unless a line says so. There is no PCB yet:
the hardware items here are requirements for the PCB design, not changes to an existing board.

This file sets the direction for the open parts of the system: how the ESP32-C6 uses its configuration
to water, how the water amount is adjusted, how faults are found with one pressure sensor, how
irrigation is suspended and resumed, and what the C6 expects from the companion AI module (ESP32-S3).
The AI module itself is described in [AI Platform](../platform/ai/README.md).

## Contents

* [Decisions](#decisions)
* [How the water amount is set](#how-the-water-amount-is-set)
* [Line parameters](#line-parameters)
* [Water pressure](#water-pressure)
* [Line calibration and fault detection](#line-calibration-and-fault-detection)
* [Emergency watering](#emergency-watering)
* [Suspend and resume](#suspend-and-resume)
* [Clock](#clock)
* [Where each setting lives](#where-each-setting-lives)
* [Hardware requirements](#hardware-requirements)
* [Platform Sensors: discovery and inventory](#platform-sensors-discovery-and-inventory)
* [AI module](#ai-module)
* [Phases](#phases)
* [Later: backup battery mode](#later-backup-battery-mode)

## Decisions

| Topic | Decision |
|---|---|
| Who decides | The C6 always decides and drives the valves. The S3 and the server only suggest. With no S3 and no server, the C6 still waters correctly. |
| Water demand | ET0, FAO-56 Penman-Monteith, from air temperature, humidity, wind speed and solar. A formula in C++, not a model. Site values: latitude and elevation. |
| Water amount | The user program is the baseline and the calibration point. The system makes it longer or shorter, relative to the ET0 at the time the program was set. No crop coefficient (Kc) tables. |
| Plant input from the user | One sensitivity category per line: sensitive, normal, tolerant. |
| Rain | No rain gauge. Rain does not change the water amount. Stopping irrigation is a separate function: user suspend, and an optional area soil moisture sensor. |
| External weather forecast | None. Live input is the station's own sensors only. |
| What the AI does | Forecasts from local data: ET0 for the next 24, 48 and 72 hours, and heat (hamsin / sharav) risk. |
| Water pressure | One XDB401 on the main line. It gives the effective watering time, the line signatures and most fault detection. |
| Flow meter | Optional, for faults only. Not needed for the water amount. |
| Wind direction | Needed for hamsin (east wind). AS5600 magnetic vane, analog output, on the Platform Sensors. |
| Clock | No RTC chip. The time comes from SNTP or from the phone. No valid time, no scheduled watering. |
| AI training and model | Offline training, tree model on the S3. Details in [AI Platform](../platform/ai/README.md). |

## How the water amount is set

Everything is relative to the user's baseline program. The program already holds the real need of the
line (plants, drippers, soil), so the system does not need to know it.

```
adjust factor = ET0 (forecast or today) / ET0 reference       ET0 reference = when the program was set
run time      = baseline run time x adjust factor              within min and max limits
effective     = run time, counted only while the pressure is good enough (see Water pressure)
```

* Without the AI the C6 uses today's ET0 (reactive). With the AI it uses the ET0 forecast, so it waters
  more before a hot day instead of after it.
* The ET0 reference is stored with the program. When the user changes the program, the reference is
  taken again.

## Line parameters

Per valve, added to the configuration (protocol revision 2):

| Field | Meaning |
|---|---|
| Dripper type | Pressure-compensating (PC) or not |
| Minimum pressure | Below it the line does not get its full flow |
| Sensitivity | Sensitive (vegetables, lawn), normal, tolerant (trees, succulents). Sets the emergency margin. |
| Emergency | Enabled, maximum events per day and per week |
| Auto resume | Which resume triggers apply to this valve (see Suspend and resume) |

Field sizes and the binary layout are decided when the protocol is changed, in `doc/stractures.md` and
`configuration.h` together.

## Water pressure

| Case | Behaviour |
|---|---|
| Pressure good | Effective time counts. |
| Low pressure, PC drippers | Effective time counts only above the line's minimum pressure. The run is extended until the effective time is reached, up to the maximum open time. |
| Low pressure, non-PC drippers | Effective time is weighted by √(P / P nominal). P nominal is the pressure measured with that line open during calibration. |
| No pressure | Close the valve. Set a "not done" bit for the event. Defer until pressure returns, then run it, with extra time for the ET0 accumulated meanwhile. MQTT fault event. |
| Pressure sensor not answering (ADS1115 #1) | No verification is possible: no valve is opened. Critical MQTT alert. |

The maximum open time per valve is always applied.

**Sensor position:** a configuration value, before or after the filter.

* After the filter (preferred): the sensor sees what the lines really get. A slow fall over weeks means
  the filter is clogging.
* Before the filter: a clogged filter is not seen directly. It is found indirectly (see below).
* Changing the position resets the line signatures; calibration runs again.

## Line calibration and fault detection

**Calibration:** all valves closed, read the static pressure. Open one line alone, wait until it is
stable, read the pressure. The **pressure drop** is the line's signature (more drippers, bigger drop).
Close it and go to the next line.

* Run at installation, then on a schedule (configuration), at night.
* Every normal watering of a single line gives the same measurement, so monitoring runs at no cost.
* The signature is the median of many measurements, so single outliers drop out.
* Only one line is open while a signature is measured.

**What it finds:**

| Observation | Meaning |
|---|---|
| Valve current present, no pressure drop | Valve not opening or line blocked (hydraulic fault) |
| No valve current | Coil or wiring fault (electrical fault) |
| Drop much larger than the signature | Leak or broken pipe |
| Signature of one line changes and stays | Drippers added or clogged on that line |
| Signatures of all lines get smaller together | Filter clogging (the indirect check, with the sensor before the filter) |
| Pressure falls with all valves closed | External use (a garden tap on the same line) or a leak. Short: ignored. Long or at night: leak alert. |

**External use (garden tap):** a measurement uses only the step at the moment a valve opens or closes,
never an absolute value. If the static pressure before the opening is not stable, the sample is dropped
and taken again later. A drop that does not match a valve edge is external. An alert needs a consistent
pattern over several waterings, not one event.

**Valve current:** one current sensor on the common 24 VAC line, read by ADS1115 #1 AIN3.

## Emergency watering

The existing `ProgramTyEmergency` type, with a source field:

| Source | Started by | Rules |
|---|---|---|
| Manual | User or server | Skips the automatic caps. Keeps the pressure checks and the maximum open time. Works during suspend. |
| Auto | Heat forecast | Respects the caps per day and per week. Cancelled if a manual event ran recently. |

**Auto trigger:** the ET0 accumulated (forecast) until the next scheduled watering exceeds the ET0 of one
baseline cycle by more than the line's margin. The margin comes from the sensitivity category (small for
sensitive, large for tolerant). The top-up is short, early in the morning.

Every emergency event is sent to MQTT with its source and reason. Many manual events on a line mean the
automatic margin is too loose.

## Suspend and resume

The protocol already reserves `CommandSuspendValve` and `CommandReleaseValve` (4 and 5, commented out).

**Suspend:** a command from the phone or the server, for the whole system or one valve, with an optional
end (number of days or a date). The user suspends because the ground is wet, so the accumulated ET0 is
reset at the start of the suspend.

**Automatic resume** (if the user forgot), each trigger enabled in the configuration:

| Trigger | Condition |
|---|---|
| Time | The end date or the number of days is reached. |
| ET0 | The ET0 accumulated since the suspend exceeds one baseline cycle. |
| Heat | Heat forecast, for sensitive lines. |
| Soil | The area soil moisture sensor reads dry (if fitted). |
| Maximum | The maximum suspend days of the configuration. |

* No catch-up after a resume: the ground was wet, so the normal program continues.
* Every resume is sent to MQTT with its trigger.

**Area soil moisture sensor (optional):** one capacitive sensor for the whole area, not per plant. It
only stops and resumes: wet ground after rain starts a suspend, dry ground ends it. Separate wet and dry
thresholds (hysteresis). It never changes the water amount. If it fails, the other triggers still work.

## Clock

* The C6 runs on its own lithium battery, so it keeps the time while it is powered. It is awake, so the
  time comes from the main crystal.
* Time sources: SNTP, or the phone during the SoftAP connection (a time field is added to the SoftAP
  payload).
* A "time valid" flag. Without a valid time no scheduled watering runs, and an alert is sent when the
  network returns. Manual commands still work.
* Optional, off by default (configuration): store the time in flash every hour and restart from the last
  stored time after a power loss. It is only a lower bound, because the length of the outage is unknown.
* To measure: the C6 current while awake. The battery life decides how long the time survives a power cut.

## Where each setting lives

Kconfig holds only compile-time limits (number of valves, programs per valve and so on). Everything in
this plan is set at runtime, in one of four places:

| Place | Written by | Holds |
|---|---|---|
| `ENABLE_HW` mask (`HardwareEnable`, `setup` NVS) | Phone app, Configuration Mode | Which hardware is fitted, and facts about how it is fitted |
| `ENABLE_SW` mask (`SoftwareEnable`, `setup` NVS) | Phone app, Configuration Mode | Which software features run |
| Site values (`setup` NVS keys) | Phone app, Configuration Mode | Numbers that describe the site |
| Irrigation profile (`config` partition) | MQTT `Configuration` command | Everything about how the lines are watered |

Runtime state that the device learns (line signatures, ET0 reference, accumulated ET0, suspend state,
"not done" bits) is not configuration. It is kept in its own NVS namespace so a reboot keeps it.

**New `HardwareEnable` bits** (proposal, next free bits; added to `flash.h` and `mod_types.yaml` together):

| Bit | Name | Meaning |
|---|---|---|
| 0x800 | `SensorWindDirection` | AS5600 vane fitted on a Platform Sensors board |
| 0x1000 | `SensorSoilMoisture` | Area soil moisture sensor fitted (ADS1115 #2). The existing `SensorSoile` stays for the soil temperature. |
| 0x2000 | `ValveCurrent` | Valve current sensor fitted (ADS1115 #1 AIN3) |
| 0x4000 | `FlowMeter` | Flow meter fitted (C6 GPIO 2 or 3) |
| 0x8000 | `PressureAfterFilter` | ON: the pressure sensor is after the filter. OFF: before it. |

**New `SoftwareEnable` bits** (proposal):

| Bit | Name | Meaning |
|---|---|---|
| 0x02 | `AutoEmergency` | Automatic emergency watering before a forecast hot day |
| 0x04 | `AutoResume` | Automatic resume after a suspend (the triggers per valve are in the profile) |
| 0x08 | `LineCalibration` | Scheduled line calibration and the fault checks |
| 0x10 | `StrictTime` | ON: no scheduled watering without a synchronised time. OFF: after a power loss, restart from the last time stored in flash. |

With `DEVICE_DEFAULT_SW_HW_ENABLE` all bits start ON, so each bit is named so that ON is the safe value.

**New site values** (`setup` NVS keys, a new `site` section in `mod_types.yaml`): `LATITUDE`,
`ELEVATION` (for ET0), `WIND_NORTH_OFFSET` (for the vane). The phone also sends the current time in
Configuration Mode; it is set, not stored.

**Irrigation profile** (`config` partition, protocol revision 2): the [line parameters](#line-parameters),
emergency caps, auto resume triggers per valve and the maximum suspend days, the calibration schedule,
the soil moisture wet and dry thresholds, and the minimum and maximum adjust factor. Suspend and resume
are commands, not part of the stored profile.

## Hardware requirements

For the PCB design.

**Mainboard:**

| Item | Detail |
|---|---|
| ADS1115 #1 (0x48) | AIN0 XDB401 pressure, AIN1 wind speed, AIN2 board temperature (as now), **AIN3 valve current** (new). |
| ADS1115 #2 (0x49, ADDR to VDD) | Same I2C bus. AIN0 area soil moisture (optional, capacitive, 3-pin connector). AIN1 to AIN3 spare. Same protection per channel as #1, plus a 1 MΩ pull-up. |
| Valve current sensor | On the common 24 VAC line (shunt or current transformer) to ADS1115 #1 AIN3. |
| Flow meter (optional) | Pulse input on C6 GPIO 2 or 3 (both free), pull-up, ESD, small RC. Counted by the PCNT peripheral. A connector, not always fitted. |
| ESP32-S3 power switch | Already in the design (Q1/Q2, TCA9555 P13). Used in backup battery mode. |

**Platform Sensors (STM32C011):**

| Item | Detail |
|---|---|
| Wind direction input | 3-pin connector (3.3 V, GND, OUT) to a free ADC pin from J3 (check which of PA6 and PA7 is an ADC input). RC filter (100 nF) and ESD, as on the other inputs. |
| Disconnect detection | 1 MΩ pull-up to 3.3 V on every analog input (solar, wind speed, wind direction, AUX), after any divider. A missing sensor reads at the top of the range. |
| AUX input | One spare protected input (ESD, RC, pull-up, place for a divider) on a free ADC pin, for a future sensor without a new board. |

**Wind direction device:**

* AS5600 module, with its diametric magnet, under the vane shaft, 1–3 mm gap, inside a sealed printed
  housing. The magnet works through a ~1 mm plastic wall, so the shaft does not enter the box.
* Stainless sealed bearings (2RS). No steel screws near the magnet. Conformal coating on the module.
* AS5600 output: analog, reduced range (10–90 % VDD), burned once into OTP with a jig. A value at a rail
  then means "disconnected". DIR pin tied to GND. North offset is a configuration value.

## Platform Sensors: discovery and inventory

One or more Platform Sensors boards share the RS-485 bus. Today the address is fixed (`Slave = 1` in
`platform_modbus.h`).

| Step | Detail |
|---|---|
| UID | Each STM32 reports its 96-bit factory UID. |
| Discovery | A new board starts unaddressed. The C6 broadcasts "who is there". Boards answer after a random delay. The C6 gives each UID an address and stores the UID → address map in NVS. A replaced board is found again the same way. |
| Inventory register | Bit mask of the sensors found. I2C sensors: probe the address and read the chip ID. Analog sensors: a reading at the top of the range for N samples is "not connected". |
| Health | The board probes again from time to time. A missing sensor sets a status bit. The C6 compares the inventory with the expected sensors (HW enable mask) and sends an MQTT fault on a mismatch. |
| Wind direction register | The planned `Wind` slot or a new register. Angle in 0.1° after the north offset, or "invalid". |
| Factory reset | A way to return a board to "unaddressed", for example an input held at boot. |

## AI module

The companion AI module (ESP32-S3) forecasts, from the station's own data only, the ET0 for the next
24, 48 and 72 hours and the heat (hamsin / sharav) risk, each with a confidence. It sends these values to
the C6. The C6 uses the forecast ET0 in the adjust factor and in the emergency and resume triggers, within
its own limits. Without an answer from the S3 the C6 uses today's ET0.

Training, model build, firmware and fleet details: [AI Platform](../platform/ai/README.md).

## Phases

| Phase | Name | Content | Needs |
|---|---|---|---|
| 1 | Hardware requirements | Freeze the list above, then the PCB design. | — |
| 2 | Configuration in use | Protocol revision 2 (line parameters, emergency source, suspend commands, time field), parser and validation, valve engine, pressure handling, emergency, suspend and resume, MQTT events. | — |
| 3 | Line calibration | Signatures, valve current, fault table, external-use filtering, filter check. | 2 |
| 4 | Platform discovery | UID discovery, inventory, health, wind direction register. | 1 |
| 5 | Water balance (no AI) | ET0, adjust factor, reactive auto emergency, ET0 resume trigger, soil sensor triggers. Telemetry: wind direction, soil moisture, valve current, ET0. | 2 |
| 6 | Data collection | Server store of telemetry and events. IMS history and station calibration ([AI Platform](../platform/ai/README.md#data)). **Start now, in parallel**: every day not stored is lost. | — |
| 7 | AI training | See [AI Platform](../platform/ai/README.md#training). | 6 |
| 8 | AI module firmware | See [AI Platform](../platform/ai/README.md#firmware-design). | 5, 7 |
| 9 | Fleet | See [AI Platform](../platform/ai/README.md#fleet). | 8 |

After phase 5 the system is complete without the AI. The AI only makes it act earlier.

## Later: backup battery mode

Two different batteries, not to be mixed up:

* **C6 lithium battery:** connected to the C6 only. It keeps the C6 (and its clock) running during a power
  cut. It does not power the S3, the valves or the sensors.
* **Backup battery (24 V, 2 × 12 V SLA, later):** powers the system when the mains fail, as described in
  [Power Architecture](PowerArchitecture.md). "Backup battery mode" below means running from it.

The S3 has no battery. It is fed from the main box 5 V through the P13 switch, so it is off whenever that
5 V is off.

| Step | Detail |
|---|---|
| S3 on demand | On the backup battery the S3 is off (P13). The C6 switches it on for one forecast and off again. See [AI Platform](../platform/ai/README.md#power). |
| History on the C6 | The C6 keeps its own 72 h ring buffer (about 3 KB), because the S3 is off on the backup battery. |
| No network | The C6 stores telemetry in an internal flash partition (about 6 KB per day) and sends it when the network returns. |
