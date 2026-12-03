#pragma once

#include <cstdint>

// VCU (vehicle control unit, ESP32) CAN decoding: gear, pedal position and the
// VCU's own health.
//
// Spec-of-record: the team's canbus repo, json/messages.json, for the layouts;
// the VCU repo's docs/vcu-can-spec.md (interface v2) for what each field means
// and when it is sent. Not anything in this repo.
//
// Standard 11-bit identifiers and LITTLE endian, like the WaveSculptor. What is
// different, and fails silently if forgotten:
//
//   * The frames are SHORTER than 8 bytes. VCUPedalState is DLC 7 and VCUState
//     DLC 6. A reader that drops frames under 8 bytes never sees either.
//   * The 0x600 block is shared. The VCU sends 0x600 and 0x603-0x605; 0x601
//     and 0x602 come from the physical driver dashboard and 0x606 from a pedal
//     node. Only the VCU's own frames prove the VCU is alive.
//
// The dashboard only listens. It never sends VCUConfig or DashboardRegen.
namespace vcu {

constexpr uint32_t kIdPedalState    = 0x600;  // VCU, every 100 ms
constexpr uint32_t kIdConfig        = 0x601;  // driver dashboard -> VCU, on a button press
constexpr uint32_t kIdDashboardRegen = 0x602; // driver dashboard -> VCU, every 100 ms
constexpr uint32_t kIdError         = 0x603;  // VCU, every 100 ms
constexpr uint32_t kIdState         = 0x604;  // VCU, every 100 ms
constexpr uint32_t kIdLog           = 0x605;  // VCU, text log, on an event
constexpr uint32_t kIdPedalCommand  = 0x606;  // pedal node -> VCU, every 10 ms

// The window the kernel filter must accept. 0x607 is unused; the mask stays a
// clean power of two.
constexpr uint32_t kIdRangeFirst = 0x600;
constexpr uint32_t kIdRangeLast  = 0x607;

// Each message's length. A shorter frame is not decoded (vcu-can-spec.md,
// "Conventions"), because the bytes past its end are not part of it.
constexpr uint8_t kDlcPedalState = 7;
constexpr uint8_t kDlcError      = 8;
constexpr uint8_t kDlcState      = 6;

// VCUPedalState.flags
enum PedalFlag : uint8_t {
    PedalsFromCan      = 1u << 0,
    RegenFromDashboard = 1u << 1,
    // The accelerator input is healthy. While it is not, the VCU sends 0 for
    // the accelerator -- which would read as "full regen" on the pedal bar.
    AcceleratorOk      = 1u << 2,
    BrakeOk            = 1u << 3,
    RegenOk            = 1u << 4,
    BrakeActive        = 1u << 5,
};

// VCUState.direction
constexpr int8_t kDirectionReverse = -1;
constexpr int8_t kDirectionNeutral = 0;
constexpr int8_t kDirectionForward = 1;

// VCUState.mode. CUSTOM_CONTROL is one-pedal drive (VCU decision D16), the mode
// the VCU starts in.
constexpr int8_t kModeCurrentControl  = 0;
constexpr int8_t kModeVelocityControl = 1;
constexpr int8_t kModeCruiseControl   = 2;
constexpr int8_t kModeOnePedal        = 3;

// VCUState.state
constexpr int8_t kStateStartup    = 0;
constexpr int8_t kStateRunning    = 1;
constexpr int8_t kStateParked     = 2;
constexpr int8_t kStatePitLimiter = 3;
constexpr int8_t kStateFault      = 4;

enum class FrameKind {
    Unknown,
    PedalState,
    Error,
    State,
};

struct DecodedFrame {
    FrameKind kind = FrameKind::Unknown;

    // Sent by the VCU itself, so it proves the VCU is alive -- even when the
    // frame is too short to decode, the same rule the VCU applies to the motor
    // controller. False for the frames other nodes send into this block.
    bool fromVcu = false;

    // PedalState (0x600). Fractions 0..1 of the travel, as the VCU is USING
    // them: after filtering, clamping and fault handling.
    float accelerator = 0.0f;
    float braking = 0.0f;
    float regen = 0.0f;
    uint8_t pedalFlags = 0;

    // Error (0x603)
    uint16_t errorCode = 0;     // latched faults; non-zero means the VCU commands zero current
    uint16_t activeFaults = 0;  // latched faults whose cause is still present
    uint16_t warningCode = 0;   // conditions that do not stop the car
    uint8_t refusedRequest = 0; // latest refused driver request, held 1 s
    uint8_t refusalReason = 0;

    // State (0x604)
    int8_t direction = kDirectionNeutral;
    int8_t mode = kModeOnePedal;
    int8_t state = kStateStartup;
    uint8_t speedLimitKmh = 0;     // speed cap in force; 0 when no motion is commanded
    float cruiseTargetKmh = 0.0f;  // 0 when not in cruise
};

// Decodes one frame from the VCU block (0x600-0x607).
//
// Pure: depends only on its arguments, touches no I/O, holds no state. `data`
// must point to `dlc` bytes. A frame shorter than its message, or an
// identifier the dashboard does not consume, returns FrameKind::Unknown.
DecodedFrame decode(uint32_t canId, const uint8_t *data, uint8_t dlc);

// True when `canId` lies in the VCU block (0x600-0x607), whoever sent it.
bool isVcuBlockFrame(uint32_t canId);

// True when the VCU itself sends `canId` (0x600, 0x603, 0x604, 0x605).
bool isSentByVcu(uint32_t canId);

} // namespace vcu
