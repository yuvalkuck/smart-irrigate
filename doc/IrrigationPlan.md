# Irrigation Plan

[← Back to the main README](../README.md)

This file holds only what is decided for the firmware and the hardware. Everything still open is in
[Open Questions](OpenQuestions.md), referenced here by its ID (for example Q7). The water decision
and the AI training are not part of this repository.

There is no PCB yet. The hardware items here are requirements for the PCB design. The requirements and
the software settle first; the board comes after.

## Contents

* [Rules](#rules)
* [Water amount](#water-amount)
* [Water pressure](#water-pressure)
* [Line calibration](#line-calibration)
* [Emergency watering](#emergency-watering)
* [Suspend and resume](#suspend-and-resume)
* [Clock](#clock)
* [Batteries](#batteries)
* [Settings](#settings)
* [Hardware requirements](#hardware-requirements)
* [Platform Sensors](#platform-sensors)
* [AI module](#ai-module)


## Rules

* **No external network.** Nothing in the system downloads or updates from outside. External data comes
  in only as files downloaded by hand. The central MQTT server is part of the system. SNTP: Q53.
* **No weather forecast service.** Forecasts come only from the AI module and the station's own data.
* **Standalone first.** Each irrigation computer works alone. The MQTT center can control more than one
  system.
* **Cheap, separate sensors.** No sensor kits.
* **No rain gauge.** The water amount changes only from the watering logic. Stopping irrigation is a
  separate function (see [Suspend and resume](#suspend-and-resume)).

## Water amount

* The user program is the base.
* The water amount is calculated on the device from the evaporation (Penman-Monteith, from the station's
  own sensors) and the setup of each line. The method is not part of this repository.
* **Setup inputs per line:** plant, plant age, soil type, place (in the ground or in a pot), outdoor or
  indoor, dripper type (pressure-compensating or not), dripper flow, drippers per plant, and the date the
  program is set. For a pot: the pot depth. Hydraulic information per line: Q5. Storage: Q6.
* **Installation values,** written once into the station at installation, from the phone (a phone is
  needed in any case: to set up Wi-Fi, or to set up the station when there is no network):
  * latitude, from the phone's GPS;
  * wind sensor height, set by the installation instructions;
  * elevation is not entered: it is derived from the measured air pressure.
* **The user's setting always overrides the system's suggestion.** The user can switch off the weather
  adjustment for any line.

## Water pressure

The XDB401 sits on the main line, not on each line.

| Case | Behaviour |
|---|---|
| Low pressure | The run is completed so the line gets its water. Method: Q7. |
| No pressure | The event is marked "not done" and deferred until there is pressure. |
| No pressure reading (ADS1115 not answering) | No valve is opened. The pressure cannot be checked, and a valve opened without it may damage the system. |

**Sensor position:** before or after the filter, set in the configuration. The first installation may be
before the filter.

## Line calibration

* Each line is opened alone for a short time, to learn what to expect from it on the main line pressure
  sensor, and to check that its valve works. Method: Q9, Q10, Q11.
* A regular garden tap may sit on the same line. This is handled in the background. Method: Q12.
* The current of the valves is measured on the common 24 VAC line (ADS1115 #1 AIN3), to tell an
  electrical fault from a hydraulic one. Sensor type: Q13.
* Flow meter: optional, for faults only. The water amount does not depend on it.

## Emergency watering

* The existing `ProgramTyEmergency` type, born for manual use, is used for it.
* It is also used automatically, when the AI module decides that the plants of a line need water before
  their next watering (not part of this repository).
* Details: Q14, Q16.

## Suspend and resume

* The user can suspend irrigation (for example a run of rainy days).
* Irrigation resumes by time, or by a change in temperature if the user forgot.
* **Area soil moisture sensor (optional):** one sensor for the whole area, not per plant. It sits outdoors
  near the irrigation computer, where no line waters it, so it measures only rain and the natural drying
  of the soil. It stops or delays irrigation on all outdoor lines after rain. It does not check the
  watering of any line and does not change the water amount. Rain is taken as even over the whole field;
  an area with another microclimate gets its own system. Thresholds: Q19. Type: Q50.

## Clock

* No RTC chip. The C6 lithium battery keeps the C6 and its clock running during a power cut.
* Time sources: SNTP, or the phone when there is no Wi-Fi.
* Optional: store the time in flash every hour and continue from it after a power loss. It can be
  switched off in the software configuration. Default: Q21. No valid time: Q20.

## Batteries

* **C6 lithium battery:** connected to the C6 only.
* **The S3 has no battery.** It is fed from the main box 5 V through the P13 switch.
* **Backup battery (24 V, later):** when the system runs from it, the S3 is off to save power. The C6 can
  switch it on for a forecast and off again. History for this: Q51.
* **No network at all (later):** the C6 stores data in flash until the network returns. Size and place: Q52.
  An external flash chip is a long-term option.

## Settings

* Kconfig holds only compile-time limits.
* Which hardware is fitted and which software features run: the `ENABLE_HW` / `ENABLE_SW` masks
  (`HardwareEnable` / `SoftwareEnable` in `components/flash/include/flash.h`).
* Placement of the new settings: Q22. New bits and keys: Q23, Q24, Q25.

## Hardware requirements

For the PCB design.

**Mainboard:**

| Item | Detail |
|---|---|
| ADS1115 #1 | AIN0 XDB401 pressure, AIN1 wind speed, AIN2 board temperature (as now), AIN3 valve current. |
| ADS1115 #2 (0x49) | Same I2C bus. Area soil moisture sensor (optional). Other channels spare. |
| Flow meter (optional) | A connector for a flow meter. Pin: Q26. |
| ESP32-S3 power switch | Already in the design (transistors Q1/Q2, TCA9555 P13). |

**Platform Sensors:**

| Item | Detail |
|---|---|
| Wind direction input | For the AS5600 vane. Pin: Q28. |
| Disconnect detection | A pull-up resistor on each analog input, so a missing sensor is detected. Value: Q49. |
| AUX input | Q27. |

**Wind direction device:**

* Needed for hamsin (east wind).
* AS5600 magnetic sensor with its magnet, inside a sealed housing. The magnet works through the plastic
  wall, so the device is waterproof. The AS5600 sits on the device, under the shaft, and connects to the
  Platform Sensors with an analog output. Output mode: Q29.

## Platform Sensors

* More than one Platform Sensors board can sit on the RS-485 bus, when one board has no room for all the
  sensors.
* The C6 asks who is there, gets each board's UID with its sensor inventory, and gives each board an
  address.
* Each board finds which sensors are connected: I2C sensors by probing them, analog sensors by the
  pull-up (a missing sensor reads at the top of the range).
* Open: Q30, Q31.

## AI module

The AI module (ESP32-S3) forecasts from its own model and the collected data only, so the system can
prepare the plants for what is coming (for example a hamsin). The firmware side is in
[AI Platform](../platform/ai/README.md). Open: Q38 to Q41, Q51.
