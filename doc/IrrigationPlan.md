# Irrigation Plan

[← Back to the main README](../README.md)

This file holds only what is decided. Everything still open is in
[Open Questions](OpenQuestions.md), referenced here by its ID (for example Q7).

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

Three layers:

1. **User program.** The user estimates how much water the plants need when the program is set. This is
   the base.
2. **Daily prediction.** The AI prediction adds or subtracts water from the user program for the coming day.
3. **Sensors.** The station's sensors detect unexpected behaviour during the day (hamsin, frost) and decide
   what to do with it. Water given now has to cover the time until the next watering, so the system must
   estimate how an event will develop. The history is used to find past events and learn how they
   developed.

* **Water = evaporation × plant coefficient × line coefficient.**
  * **Evaporation:** calculated from the station's own sensors with the Penman-Monteith formula (hourly
    form), taking the AI forecast into account. It uses temperature, humidity, wind speed, radiation and
    pressure. The soil heat flux (G) is estimated from the radiation until the station has its own soil
    temperature data; then the soil temperature is used. The system has no evaporation pan.
  * **Plant coefficient:** per crop and growth stage, from existing tables, relative to the calculated
    (Penman) evaporation. A bigger plant loses more water. The tables are a starting point only: they have
    no area parameters and do not follow climate change. Table source and correction: Q2.
  * **Line coefficient:** fixed per line, from the soil type and the place the plants are planted (in the
    ground or in a pot). One value or more: Q69.
* **Setup inputs per line:** plant, plant age, soil type, place (in the ground or in a pot), outdoor or
  indoor, dripper type (pressure-compensating or not), dripper flow, drippers per plant, and the date the
  program is set. For a pot: the pot depth.
* **Pots.** The pot volume matters; the setup asks for the pot depth. A planter is taken as a long pot with
  several plants in it.
  * Many pots on one line: the deepest pot sets the line. The system suggests the dripper that fits each
    shallower pot, so it gets water in proportion to its depth.
* **Installation values,** written once into the station at installation, from the phone (a phone is
  needed in any case: to set up Wi-Fi, or to set up the station when there is no network):
  * latitude, from the phone's GPS;
  * wind sensor height, set by the installation instructions;
  * elevation is not entered: it is derived from the measured air pressure.
* **Few waterings a day.** Each watering must be long enough for the water to reach the lower soil layers.
* The climate is getting warmer year by year, and a hotter year makes the events harder. The model has to
  include this trend (Q37; method in [AI Platform](../platform/ai/README.md#models)).
* Watering at noon loses water to evaporation, but extra water during the day is sometimes needed and is
  allowed. When: Q61.
* **Acting on an event, per line.** Each line has a soil water reserve: the water the soil around the
  roots holds before the plants are stressed. If the extra evaporation until the line's next watering
  is larger than part of this reserve, the line is watered now; otherwise it waits for its next
  watering.
  * The reserve comes from tables, by soil type and root depth (FAO-56 "readily available water", RAW).
    Root depth comes from tables, by plant and age (the user cannot know it without digging). In a pot,
    the pot depth.
  * The user can change the threshold, like any other value.
* Too much water also harms the plants. Limits: Q62.
* The system must not depend on the end user to change the program as the plants grow or the weather
  changes. Scaling: Q1. Site values: see Installation values.
* **Plan suggestion.** The system suggests a plan from the setup inputs and the plant coefficient tables.
  Without a central server the suggestion is in the Android app; with a central server it is in the
  server software.
* **The user's setting always overrides the system's suggestion.**
  * The user can change the plant or line coefficient, or cancel it (value 1, no effect). The weather
    still changes the water amount.
  * The user can switch off the weather adjustment for any line.
* **Rain.** Only outdoor lines are affected. Without a rain gauge, rain is found by:
  * a model on the device, trained on the PC from the IMS history (rain is the label only, never an input),
  * the area soil moisture sensor (see [Suspend and resume](#suspend-and-resume)),
  * a user suspend.
* Plant information per line: Q4. Hydraulic information per line: Q5. Storage: Q6.

## Water pressure

The XDB401 sits on the main line, not on each line.

| Case | Behaviour |
|---|---|
| Low pressure | The run is completed so the line gets its water. Method: Q7. |
| No pressure | The event is marked "not done" and deferred until there is pressure, with an addition if needed (amount: Q8). |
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
* It is also used automatically: when unexpected heat comes between waterings (for example watering every
  3–4 days), the system pre-waters to save the plants, depending on the plants of the line.
* Details: Q14, Q15, Q16.

## Suspend and resume

* The user can suspend irrigation (for example a run of rainy days).
* Irrigation resumes by time, or by a change in temperature if the user forgot. Other conditions: Q17.
  Water balance at suspend and resume: Q18.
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
prepare the plants for what is coming (for example a hamsin). Details are in
[AI Platform](../platform/ai/README.md): a short model (24 h) and a long model (until the next watering,
up to 7 days); once a day the short model checks the earlier decisions. Open: Q32 to Q48, Q51, Q71, Q72.
