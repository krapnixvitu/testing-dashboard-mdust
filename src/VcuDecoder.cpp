#include "VcuDecoder.h"

namespace vcu {
namespace {

// Fractions are uint16 with a scale of 0.0001: raw 10000 is 100 %.
constexpr float kFractionScale = 0.0001f;
// Cruise target is uint16 with a scale of 0.1 km/h.
constexpr float kCruiseTargetScale = 0.1f;

uint16_t readU16Le(const uint8_t *p)
{
    return static_cast<uint16_t>(static_cast<uint16_t>(p[0])
         | (static_cast<uint16_t>(p[1]) << 8));
}

int8_t readI8(const uint8_t *p)
{
    return static_cast<int8_t>(p[0]);
}

} // namespace

bool isVcuBlockFrame(uint32_t canId)
{
    return canId >= kIdRangeFirst && canId <= kIdRangeLast;
}

bool isSentByVcu(uint32_t canId)
{
    return canId == kIdPedalState || canId == kIdError || canId == kIdState
        || canId == kIdLog;
}

DecodedFrame decode(uint32_t canId, const uint8_t *data, uint8_t dlc)
{
    DecodedFrame out;
    out.fromVcu = isSentByVcu(canId);
    if (data == nullptr)
        return out;

    switch (canId) {
    case kIdPedalState:
        if (dlc < kDlcPedalState)
            break;
        out.kind = FrameKind::PedalState;
        out.accelerator = readU16Le(data + 0) * kFractionScale;
        out.braking = readU16Le(data + 2) * kFractionScale;
        out.regen = readU16Le(data + 4) * kFractionScale;
        out.pedalFlags = data[6];
        break;

    case kIdError:
        if (dlc < kDlcError)
            break;
        out.kind = FrameKind::Error;
        out.errorCode = readU16Le(data + 0);
        out.activeFaults = readU16Le(data + 2);
        out.warningCode = readU16Le(data + 4);
        out.refusedRequest = data[6];
        out.refusalReason = data[7];
        break;

    case kIdState:
        if (dlc < kDlcState)
            break;
        out.kind = FrameKind::State;
        out.direction = readI8(data + 0);
        out.mode = readI8(data + 1);
        out.state = readI8(data + 2);
        out.speedLimitKmh = data[3];
        out.cruiseTargetKmh = readU16Le(data + 4) * kCruiseTargetScale;
        break;

    default:
        // VCUConfig, DashboardRegen and VCUPedalCommand are requests TO the
        // VCU, and VCULog is free text. None of them is driver information.
        break;
    }

    return out;
}

} // namespace vcu
