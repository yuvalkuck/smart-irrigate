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
* [AIUnit](#aiunit)


## Rules

* **No external network.** Nothing in the system downloads or updates from outside. External data comes
  in only as files downloaded by hand. The central MQTT server is part of the system. SNTP: Q53.
* **No weather forecast service.** Forecasts come only from AIUnit and the station's own data.
* **Standalone first.** Each irrigation computer works alone. The MQTT center can control more than one
  system.
* **Cheap, separate sensors.** No sensor kits.
* **No rain gauge.** The water amount changes only from the watering logic. Stopping irrigation is a
  separate function (see [Suspend and resume](#suspend-and-resume)).

## Water amount

* **Three layers.** The water amount of each watering is built in three layers. The CtrlUnit firmware is
  the same with or without AIUnit.
  1. **Base program:** from the configuration, per line.
  2. **Weather adjustment (reactive), CtrlUnit:** works alone, without AIUnit. CtrlUnit computes the
     reference evapotranspiration (ET0, FAO-56 Penman-Monteith) of the last 24 hours from its live sensors
     and sets the amount to a percentage of the base program: ET0 of the last 24 hours divided by the
     reference ET0 of the month (12 values in the configuration, set by the user; the app suggests them), limited to a minimum and a maximum
     percentage from the configuration. It follows the weather that has already happened, so it is one day
     late, and it gives one value with no measure of how sure it is. Open: Q90.
  3. **Prediction (predictive), AIUnit:** when AIUnit is connected and answers, its answer replaces the
     layer 2 result (Q91). CtrlUnit asks AIUnit how much to change (AIUnit features run only with it). AIUnit looks ahead: it acts before a
     change of weather (a heat event, a cool spell, a front, the change of season) instead of the day
     after, looks up to 7 days ahead, gives a confidence (mean, spread and levels, so the user's confidence
     level chooses between saving water and safety) and learns the site from its own history. On a calm day
     its answer is close to layer 2; its value is in the changes. The method is not part of this
     repository.
* **Confidence level:** a user setting (60, 70, 80, 90 %; default 70 %): how sure the system should be
  that the plants get enough water.
* **Per line:** plant type (from a list; it sets the plant's defaults), heat sensitivity as a dry
  threshold: the share of the planned water a plant may use up before an extra watering (1.0 normal,
  lower for a sensitive plant, higher for a tolerant one; default 1.0; first method, to be tuned in
  software), switches for the weather adjustment and for the automatic emergency watering (default on; the user
  decides, for example for a line indoors), and a manual addition (minutes or percent).
* **A feature runs only when the sensors it needs are there and working;** otherwise it is off and the line
  gets the layers that still work (layer 2 without its sensors: Q90).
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
* **CtrlUnit does not judge values** (a line may fill a pond): it checks only that the data arrived whole
  (checksum, version) and the hardware safety rules (for example no valve without a pressure reading).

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
* Without AIUnit it is the user's tool for a heat event: added by hand.
* With AIUnit it is also started automatically when the module detects a heat event, on the lines
  whose emergency switch is on.
* **Skip window:** an automatic emergency watering is skipped when the line's next watering is within the
  window (default 4 hours; a user setting).
* **Covering rule,** for a request of T minutes on a line:
  * the line's valve is open now and the time left covers T: nothing more;
  * the line's valve is open now and the time left is less than T: only the difference is added;
  * the valve is closed: T in full.
* **When during a heat event:** CtrlUnit asks AIUnit per line, at the time AIUnit gave. AIUnit answers
  "water now" when the water used since the last watering, from the weather, reaches the dry threshold
  times the planned amount.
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

* No RTC chip. CtrlUnit's lithium battery keeps CtrlUnit and its clock running during a power cut.
* Time sources: SNTP, or the phone when there is no Wi-Fi.
* Optional: store the time in flash every hour and continue from it after a power loss. It can be
  switched off in the software configuration. Default: Q21. No valid time: Q20.

## Batteries

* **CtrlUnit lithium battery:** connected to CtrlUnit only.
* **AIUnit has no battery.** It is fed from the main box 5 V through the P13 switch.
* **Backup battery (24 V, later):** when the system runs from it, AIUnit is off to save power. CtrlUnit can
  switch it on for a forecast and off again.
* **No network at all (later):** CtrlUnit stores data in flash until the network returns.
* **Weather history in CtrlUnit:** the 10-minute sensor history is a ring buffer in CtrlUnit's internal flash.
  Always on with AIUnit, a switch without it (so the history goes on when AIUnit is disconnected).
  Its length is settable (for example 14 days, collected by phone); about 7 KB a day. No external flash
  chip (CtrlUnit module: Q77).

## Settings

* Kconfig holds only compile-time limits.
* **User levels,** in the app only: **novice** gets the full system with the default values; **advanced**
  can change the defaults within a range; **full control** can go beyond the range. CtrlUnit always gets every
  value, so a change of a range is a change of the app, not of the firmware. Ranges: Q89.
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
| Expansion | The I2C lines reachable (a connector or test points), for a future I/O expander. Nothing fitted now. |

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
* CtrlUnit asks who is there, gets each board's UID with its sensor inventory, and gives each board an
  address.
* Each board finds which sensors are connected: I2C sensors by probing them, analog sensors by the
  pull-up (a missing sensor reads at the top of the range).
* Open: Q30, Q31.

## AIUnit

AIUnit is layer 3 of the water amount: it answers CtrlUnit from its own model and the weather history only
(see [Water amount](#water-amount)). Its firmware is a generic engine that loads a model bundle as data; the model
of the project is private; a demo bundle is made from invented values by a public script. Details:
[AIUnit](../platform/ai/README.md). Open: Q38, Q39, Q41.
