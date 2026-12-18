#ifndef AI_UNIT_COMM_PROTOCOL_H
#define AI_UNIT_COMM_PROTOCOL_H
#include <stdint.h>

// CtrlUnit (ESP32-C6) <-> AIUnit (ESP32-S3) comm protocol (platform/ai/README.md).
// Frame on the UART: COMM_SYNC | CommHeader | payload | CRC32 (over header and payload).
// CommHeader.length is the size of the payload in bytes (0 = no payload).
// A bad CRC32, an unknown type or a wrong length: drop the frame and wait for the next COMM_SYNC.
// Every message gets an answer (at least an empty Ok). One open request per side.

#define COMM_SYNC            0x7E
#define COMM_REVISION        1
#define COMM_TIMEOUT_MS      500      // covers a flash sector erase on a bundle chunk
#define COMM_RETRIES         3        // then CtrlUnit treats AIUnit as not there

enum MessageType {
    MsgInvalid        = 0,
    MsgPing           = 1,   // liveness only
    MsgWhatsUp        = 2,   // C6 -> S3, hourly: unexpected event check
    MsgWatering       = 3,   // C6 -> S3, planned watering or unexpected event "ask again"
    MsgHistoryLength  = 4,   // C6 -> S3: minutes of telemetry the active bundle needs
    MsgTelemetry      = 5,   // C6 -> S3: telemetry records, live or a range answer
    MsgTelemetryRange = 6,   // S3 -> C6: ask for a gap
    MsgLog            = 7,   // C6 -> S3: log entry for the display
    MsgBundleBegin    = 8,   // C6 -> S3: model update
    MsgBundleChunk    = 9,
    MsgBundleEnd      = 10,
    MsgBundleAbort    = 11
};

enum CommStatus {
    StatusOk               = 0,
    StatusError            = 1,
    StatusRevisionMismatch = 2   // the answer header carries the revision of the answering side
};

// flags: bit 0 = unexpected event (request: previous answer of AIUnit; answer: AIUnit decision), bits 1-7 = CommStatus.
#define COMM_FLAG_UNEXPECTED 0x01
#define COMM_STATUS_SHIFT    1

#pragma pack(push, 4)
// sizeof(float) == sizeof(uint32_t)

// Telemetry record, protocol revision 1.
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

typedef struct {
    uint8_t revision;     // COMM_REVISION
    uint8_t type;         // MessageType
    uint8_t seq;          // request id, repeated in the answer
    uint8_t flags;        // COMM_FLAG_UNEXPECTED | (CommStatus << COMM_STATUS_SHIFT)
    uint16_t length;      // payload size in bytes
    uint16_t count;       // number of records in the payload (MsgTelemetry), 0 otherwise
} CommHeader;

// MsgWhatsUp request. Answer: no payload, unexpected event in the header.
typedef struct {
    TelemetryRecord telemetry;
} WhatsUpRequest;

// MsgWatering request.
typedef struct {
    uint32_t line;            // line id
    uint32_t planned_min;     // 0 = no watering planned now (unexpected event check)
    uint32_t last_time;       // UTC seconds of the last watering
    uint32_t last_min;        // minutes given at the last watering
    uint32_t next_in_min;     // minutes to the next planned watering
    float    dry_threshold;   // share of the planned water the plant may use up (default 1.0)
    uint32_t confidence_pct;  // 60, 70, 80, 90
    TelemetryRecord telemetry;
} WateringRequest;

// MsgWatering answer. CtrlUnit: planned + delta, <= 0 = no watering.
typedef struct {
    int32_t  delta_min;
    uint32_t ask_again_min;
} WateringAnswer;

// MsgHistoryLength answer. Request: no payload.
typedef struct {
    uint32_t minutes;         // 0 = no bundle
} HistoryLengthAnswer;

// MsgTelemetry request (also the answer to MsgTelemetryRange). Answer: no payload.
typedef struct {
    TelemetryRecord payload[];   // header.count records
} TelemetryMessage;

// MsgTelemetryRange request.
typedef struct {
    uint32_t from;            // UTC seconds
    uint32_t to;              // UTC seconds
} TelemetryRangeRequest;

enum LogSeverity {
    LogInfo    = 0,
    LogWarning = 1,
    LogError   = 2
};

#define LOG_TEXT_MAX         60

// MsgLog request. Answer: no payload.
typedef struct {
    uint32_t time;                // UTC seconds
    uint32_t severity;            // LogSeverity
    char     text[LOG_TEXT_MAX];  // printable ASCII without '\' and '~', zero-padded, not always zero-terminated
} LogEntry;

// MsgBundleBegin request.
typedef struct {
    uint32_t version;
    uint32_t size;            // bytes of the whole bundle
    uint32_t crc32;           // CRC32 of the whole bundle
} BundleBegin;

// MsgBundleChunk request.
typedef struct {
    uint32_t offset;
    uint8_t  payload[];       // header.length - sizeof(offset) bytes
} BundleChunk;

// MsgBundleBegin / MsgBundleChunk answer. MsgBundleEnd / MsgBundleAbort: no payload either way.
typedef struct {
    uint32_t next_offset;     // where CtrlUnit continues (resume after a stop)
} BundleAnswer;

// Fixed-size message before the CRC32: the header and the payload member of its type, at its full size.
typedef struct {
    CommHeader header;
    union {
        WhatsUpRequest        whats_up;
        WateringRequest       watering;
        WateringAnswer        watering_answer;
        HistoryLengthAnswer   history_length;
        TelemetryRangeRequest telemetry_range;
        LogEntry              log;
        BundleBegin           bundle_begin;
        BundleAnswer          bundle_answer;
    } payload;
} CommMessage;

// Variable-size messages: the header and a payload whose size is in header.length (records in header.count).
// MsgTelemetry message.
typedef struct {
    CommHeader       header;
    TelemetryMessage telemetry;
} CommTelemetryMessage;

// MsgBundleChunk message.
typedef struct {
    CommHeader  header;
    BundleChunk chunk;
} CommChunkMessage;

#pragma pack(pop)

#endif //AI_UNIT_COMM_PROTOCOL_H
