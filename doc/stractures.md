# Introduction
## Communication
done by MQTT server that this app is it client

## MQTT
command structure is binary, ad will use the following format:

```C++
typedef struct {
    uint16_t revision = 0x01;
    uint8_t client;         // client id
    uint8_t command;        // command id
} BaseCommand;
```
The structure of BaseCommand but it will effect the revision id.

command are part of enum Command:
```C++
enum Command {
    CommandInvalid = 0,
    CommandConfiguration = 1,
    // CommandStartValveTask = 2,
    // CommandStopValve = 3,
    // CommandSuspendValve = 4,
    // CommandReleaseValve = 5,
    // CommandGetActiveStatus = 6,
    // CommandGetNextTask = 7,
    /* Segment 2 */
    CommandRestart = 11
};
```
The content of Command enum can change depend on BaseCommand revision.
# Configuration
configuration is based on BaseCommand structure and contains the following
(as in `components/protocol/include/configuration.h`, packed to 4 bytes):

```C++
typedef struct {
    uint8_t hours;    // 0-23
    uint8_t minutes;  // 0-59
    uint16_t duration;
} Task;

typedef struct {
    uint8_t noTasks;
    uint8_t type;     // ProgramTyNormal = 0x01, ProgramTyEmergency = 0x02
    uint16_t padding;
    Task tasks[];
} Program;
// program len = sizeof(Program) + noTasks * sizeof(Task)

typedef struct {
    uint8_t noPrograms;
    uint8_t valveId;
    Program programs[];
} Valve;
// valve len = sizeof(Valve) + noPrograms * program len

typedef struct {
    BaseCommand command;
    uint32_t timestamp;
    uint8_t todayIndex;
    uint8_t noValves;
    uint16_t padding = 0;
    Valve valves[];
} Configuration;
```

Revision 2 adds the line parameters, the emergency source and the suspend commands: see
[Irrigation Plan](IrrigationPlan.md#line-parameters). The layout is decided when it is implemented.
