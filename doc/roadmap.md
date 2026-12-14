 # Roadmap

[← Back to the main README](../README.md)

**Current status:** the breadboard stage is finished. The work is now on the PCB design.

## How to read and update this list

The tasks are in two tables. **Open tasks** (Plan and Progress) are the future and the present. **Closed tasks** (Done and Cancelled) are the past.

**Statuses**

| Status | Meaning | Table |
|---|---|---|
| Progress | Being worked on now. | Open tasks |
| Plan | Not started. | Open tasks |
| Done | Finished. | Closed tasks |
| Cancelled | Dropped. | Closed tasks |

**Open tasks table**

1. The rows are ordered by priority. Priority 1 is the most important, at the top.
2. A Progress row keeps its place in the priority order. It is not moved into a separate group.
3. The priority can change as the work changes. Keep the Priority numbers in step with the row order.
4. A new task is added as Plan, at its priority.
5. When work on a task starts, change its status to Progress.

**Closed tasks table**

1. The rows are in the order they were closed, oldest first.
2. When a task becomes Done or Cancelled, remove it from the open table and add it at the end of the closed table.
3. A closed row is fixed. It keeps its place, so the history stays readable.

**Columns**

* **Priority:** (open table only) 1 is the most important.
* **Status:** the status from the table above.
* **Task:** a short name.
* **Goal:** what the task includes, in more detail. It may be empty.

## Open tasks

| Priority | Status | Task | Goal |
|---|---|---|---|
| 1 | Progress | PCB | Close the open HW issues, then order a PCB to work with. That is why more and more parts are added to the board. The steps: layout, router, send it to print, then soldering. Version 1 of both boards: the mainboard carries the FireBeetle 2 ESP32-C6 and the ESP32-S3 DevKitC-1, the power conversion, the header for the off-board relay module (J15) and the RS-485 connector for the remote sensors; the Platform Sensors board (STM32C011) is a satellite board on the sensor mast and carries an SHT41 module. Keep the 230 V PSU a separate module. |
| 2 | Progress | System integration | Make the parts work together as one system. The board needs the power, the relays and the sensor connections, so all the PCB issues are part of it. It includes the partitioning: the split into the platform (Platform Sensors) and the board (mainboard). Last step: move into the real enclosures (main box, battery box, sensor mast, roof mast, soil probe and water-line fitting, see "Physical Placement") with fuses, an RCD on the mains side, correctly rated enclosures and a manual shutoff valve on the water line. |
| 3 | Plan | Wind sensor: select where it connects | HW task. The wind sensor stays on the mainboard (ADS1115 AIN1). Add the option to connect it through the Platform Sensors instead, and to select which one is used. The selection is in the HW enable mask (NVS), with two options: `SensorWindBoard` (0x100) and `SensorWindPlatform` (0x200). Select none or one of them. |
| 4 | Plan | iconnect | Android app in `platform/iconnect`, works over Wi-Fi. It can change all NVS parameters, including the HW and SW enable masks. The exception: with AI disabled in menuconfig (`DEVICE_PLATFORM_AI_ENABLE`), it cannot change it. Not yet confirmed in code. Own session. |
| 5 | Plan | Battery gauge firmware | Read the BQ40Z80 over SMBus and report battery status and charge, only when `HardwareEnable::Battery` is ON. Find the gauge's SMBus address in the datasheet first. |
| 6 | Plan | TCA9555 driver: LEDs, button, 24 VAC enable | Write the I2C driver for the expander at 0x20 (the part is on the mainboard, there is no driver yet). Drive the 7 status LEDs (P00 to P06), read the SHOW LEDs button (P10), switch the 24 VAC converter enable (P12) only while a valve is open. What each LED shows: not defined yet. |
| 7 | Plan | Valve engine and scheduler | Run the 8 valves, each with its own logic and up to 6 water events (48 blocks in total). Each event is evaluated against the MQTT operational profile and adjusted by the environmental compensation (temperature, humidity, solar load, wind, pressure trend). |
| 8 | Plan | Configuration parser and command dispatch | Parse the binary `Command` and `Configuration` payloads received over MQTT (`doc/stractures.md`) and apply them: the profiles in the `config` partition, and the restart command. |
| 9 | Plan | "No Water Pressure" handling | When a valve is open and the XDB401 reports no water pressure, close the valve, log a fault event to MQTT, defer the irrigation cycle and poll the line until pressure returns, then resume. Open question: the valve fail-safe when the ADS1115 stops answering (close the valve, or run on a timer only). |
| 10 | Plan | Valve and fault events | Valve and fault events published to the MQTT tracking server, for example the no-pressure fault. The list of events is not defined yet. |
| 11 | Plan | STM32 Platform Sensors firmware | Firmware for the STM32C011 (STM32CubeMX project `platform/sensor/sensor_platform.ioc`). Modbus RTU slave at address 1, 9600 baud 8N1, on the RS-485 link. It answers function 0x04 and 0x03 with the SHT41, BMP581 and solar (PA0) readings, and answers a bad request with a Modbus exception (`platform/sensor/README.md`). |
| 12 | Plan | AIUnit link | UART link between the ESP32-C6 (GPIO 6 TX, GPIO 7 RX) and the companion ESP32-S3 (AIUnit). CtrlUnit asks how much to add to a watering and whether a heat event is coming, with the sensor values; AIUnit answers. The weather history is kept by CtrlUnit. AIUnit is off on battery. |
| 13 | Plan | Firmware for the power design | Implement what the Power Architecture describes. Mains-detect and battery mode, the mains valve limit, the battery round robin, Wi-Fi and AIUnit off on battery, a maximum open time per valve. |
| 14 | Plan | Live test run | Run the system for real, even without the large battery. Failure tests: power cut, Wi-Fi loss, no water pressure, a dead sensor, a reboot mid-watering (the valves must close in every case). Measure the real power draw to check the estimates, then size the battery. Confirm OTA updates or serial access with the boxes closed. |
| 15 | Plan | Outdoor soak test | Find weather and drift problems. A few weeks outdoors: condensation, heat in the main box, UV on the cables. Calibrate the wind and pressure sensors. |
| 16 | Plan | Hardware requirements of the plan | Add to the PCB design what [Irrigation Plan](IrrigationPlan.md#hardware-requirements) lists: valve current on ADS1115 #1 AIN3, ADS1115 #2 (0x49) for the optional area soil moisture sensor, optional flow meter connector, wind direction input and disconnect detection on the Platform Sensors. |
| 17 | Plan | Configuration for the new features | Configuration fields for the line information, emergency, suspend and the new enable bits. Open: Q5, Q6, Q14, Q22 to Q25 in [Open Questions](OpenQuestions.md). |
| 18 | Plan | Suspend and resume | User suspend; resume by time, or by a change in temperature if the user forgot; optional area soil moisture sensor to stop irrigation. Open: Q19. |
| 19 | Plan | Line calibration | Open each line alone to learn what to expect from it and to check its valve; valve current; garden tap on the same line handled in the background; sensor position (before or after the filter) in the configuration. Open: Q9 to Q13. |
| 20 | Plan | Platform discovery | CtrlUnit asks who is there, gets each board's UID and sensor inventory, gives addresses. Each board finds its connected sensors. Open: Q30, Q31. |
| 21 | Plan | Water amount | The user's setting overrides. Low pressure: the run is completed. No pressure: "not done", deferred until there is pressure. No pressure reading: no valve opens. Three layers: base program; weather adjustment by CtrlUnit (ET0 of the last 24 hours from the live sensors against a monthly reference, as a limited percentage); prediction by AIUnit, which replaces layer 2 when it answers. Emergency watering: skip window and covering rule. Open: Q7, Q16, Q89, Q90. |
| 22 | Plan | Clock | Time from SNTP, or from the phone without Wi-Fi. Optional hourly time save to flash, can be switched off. Open: Q20, Q21. |
| 23 | Plan | Training data | Historical weather data for the AI training, downloaded by hand as files (private). |
| 24 | Plan | AI training | In a private repository. Public: a demo history and bundle generator from made-up values, `platform/ai/training/scripts/`. |
| 25 | Plan | AIUnit firmware | UART link to CtrlUnit. A generic engine in C++ loads a model bundle from flash; CtrlUnit writes a new bundle to AIUnit. Demo bundle from `platform/ai/training/scripts/`. Open: Q38, Q39, Q41. |
| 26 | Plan | Self-update | Firmware update (OTA) for CtrlUnit and AIUnit; data update (program, configuration, AI model) by one mechanism ([Self-update](../README.md#self-update)). Open: Q76, Q77. |

## Closed tasks

| Status | Task | Goal |
|---|---|---|
| Done | Split `platform/` | `iconnect`, `sensor` and `ai` under `platform/`. |
| Done | Unit tests moved to `utest/` | GoogleTest smoke test, built on the host. |
| Done | ESP Board Manager | Pins in `components/board_manager/board_peripherals.yaml`. It replaces the hand-written GPIO setup and the `CONFIG_DYNAMIC_VALVE_GPIO_LIST` option. |
| Done | Mainboard schematic | ADS1115, MCP9700A, INA226, TCA9555 I/O expander, level shifter, status LEDs and a button. |
| Done | Platform Sensors board | STM32C011, MAX3485, solar input, protection, LEDs and test points. SHT41 and BMP581 are external. |
| Done | NVS rework | Simpler keys. The sensor enable masks are stored as a blob. |
| Done | Modbus link to the Platform Sensors | `hmodbus` RTU master and `SensorPlatform`. It is switched by the `PlatformSensor` bit of the hardware enable mask, read once at boot. The register map is `components/protocol/include/platform_modbus.h`. Builds, not yet run on a device. |
| Done | Board temperature | MCP9700A on ADS1115 AIN2, through the `ads1115` component. Sent as the last field of the MQTT telemetry string. Builds, not yet run on a device. |
| Done | More details on the GitHub project | |
| Done | Breadboard | Only test how it works, so the PCB can be changed if needed. Prove the sensors and the valve control. Pick and test the 24 VAC converter with a real valve (coil heat, buzz). |
| Cancelled | INA226 | Dropped from the mainboard. The BQ40Z80 gauge on the battery add-on reports status and charge. |
