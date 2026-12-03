// Frame decoding tests for the VCU's status frames.
//
// Every payload below is copied byte for byte from the VCU repository's own
// golden-byte tests (test/canbus/test_protocol/main.cpp), which pin what the
// VCU actually puts on the wire. If the two ever disagree, the VCU's copy wins
// and this file is what has to change.

#include "../src/VcuDecoder.h"

#include <cmath>
#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const char *what)
{
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::printf("  FAIL: %s\n", what);
    }
}

bool near(float a, double b, double tol = 1e-4)
{
    return std::fabs(static_cast<double>(a) - b) < tol;
}

void testPedalState()
{
    std::printf("VCUPedalState (0x600, DLC 7)\n");

    // accelerator 5000 (50 %), braking 10000 (100 %), regen 2500 (25 %),
    // flags PEDALS_FROM_CAN | BRAKE_ACTIVE.
    const uint8_t bytes[8] = {0x88, 0x13, 0x10, 0x27, 0xC4, 0x09, 0x21, 0};
    const vcu::DecodedFrame f = vcu::decode(vcu::kIdPedalState, bytes, 7);

    check(f.kind == vcu::FrameKind::PedalState, "decoded as PedalState");
    check(near(f.accelerator, 0.50), "accelerator 50 %");
    check(near(f.braking, 1.00), "braking 100 %");
    check(near(f.regen, 0.25), "regen 25 %");
    check(f.pedalFlags == (vcu::PedalsFromCan | vcu::BrakeActive), "flags byte 6");
    check((f.pedalFlags & vcu::AcceleratorOk) == 0, "ACCELERATOR_OK clear in this frame");
    check(f.fromVcu, "0x600 is sent by the VCU");
}

void testPedalStateIsSevenBytes()
{
    std::printf("VCUPedalState is DLC 7, not 8\n");

    // The frame the VCU sends is 7 bytes long. A decoder or reader that wants
    // 8 never sees a single pedal reading.
    const uint8_t bytes[8] = {0x88, 0x13, 0x10, 0x27, 0xC4, 0x09, 0x21, 0};
    check(vcu::decode(vcu::kIdPedalState, bytes, 7).kind == vcu::FrameKind::PedalState,
          "7 bytes decode");
    check(vcu::decode(vcu::kIdPedalState, bytes, 6).kind == vcu::FrameKind::Unknown,
          "6 bytes are too short");
    // Still proves the VCU is alive, the way any motor controller frame does.
    check(vcu::decode(vcu::kIdPedalState, bytes, 6).fromVcu,
          "a short VCU frame still counts as the VCU talking");
}

void testError()
{
    std::printf("VCUError (0x603, DLC 8)\n");

    // error_code CONTROLLER_ERROR | TIMEOUT (bits 0, 8), active_faults TIMEOUT,
    // warning_code WAIT_MOTOR_CONTROLLER | CONTROL_LOOP_OVERRUN (bits 4, 11),
    // refused DIRECTION because MOVING.
    const uint8_t bytes[8] = {0x01, 0x01, 0x00, 0x01, 0x10, 0x08, 0x01, 0x01};
    const vcu::DecodedFrame f = vcu::decode(vcu::kIdError, bytes, 8);

    check(f.kind == vcu::FrameKind::Error, "decoded as Error");
    check(f.errorCode == 0x0101, "error_code bytes 0-1, little endian");
    check(f.activeFaults == 0x0100, "active_faults bytes 2-3");
    check(f.warningCode == 0x0810, "warning_code bytes 4-5");
    check(f.refusedRequest == 1, "refused_request byte 6 (DIRECTION)");
    check(f.refusalReason == 1, "refusal_reason byte 7 (MOVING)");
    check(vcu::decode(vcu::kIdError, bytes, 7).kind == vcu::FrameKind::Unknown,
          "7 bytes are too short for VCUError");
}

void testStateReverseFault()
{
    std::printf("VCUState (0x604, DLC 6): signed direction\n");

    // REVERSE (-1), CRUISE_CONTROL, FAULT.
    const uint8_t bytes[8] = {0xFF, 0x02, 0x04, 0, 0, 0, 0, 0};
    const vcu::DecodedFrame f = vcu::decode(vcu::kIdState, bytes, 6);

    check(f.kind == vcu::FrameKind::State, "decoded as State");
    check(f.direction == vcu::kDirectionReverse, "0xFF is -1, reverse -- not 255");
    check(f.mode == vcu::kModeCruiseControl, "mode byte 1");
    check(f.state == vcu::kStateFault, "state byte 2");
}

void testStateForwardCruise()
{
    std::printf("VCUState carries speed limit and cruise target\n");

    // FORWARD, CRUISE_CONTROL, RUNNING, 120 km/h limit, 123.4 km/h cruise.
    const uint8_t bytes[8] = {0x01, 0x02, 0x01, 0x78, 0xD2, 0x04, 0, 0};
    const vcu::DecodedFrame f = vcu::decode(vcu::kIdState, bytes, 6);

    check(f.direction == vcu::kDirectionForward, "forward");
    check(f.state == vcu::kStateRunning, "running");
    check(f.speedLimitKmh == 120, "speed limit byte 3");
    check(near(f.cruiseTargetKmh, 123.4, 1e-3), "cruise target bytes 4-5, x0.1 km/h");
    check(vcu::decode(vcu::kIdState, bytes, 5).kind == vcu::FrameKind::Unknown,
          "5 bytes are too short for VCUState");
}

void testOtherSendersInTheBlock()
{
    std::printf("Frames other nodes send into 0x600-0x607\n");

    const uint8_t bytes[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    // VCUConfig and DashboardRegen come from the physical driver dashboard,
    // VCUPedalCommand from a pedal node. None of them proves the VCU is alive.
    check(!vcu::decode(vcu::kIdConfig, bytes, 5).fromVcu, "0x601 is not from the VCU");
    check(!vcu::decode(vcu::kIdDashboardRegen, bytes, 8).fromVcu, "0x602 is not from the VCU");
    check(!vcu::decode(vcu::kIdPedalCommand, bytes, 6).fromVcu, "0x606 is not from the VCU");
    check(vcu::decode(vcu::kIdLog, bytes, 8).fromVcu, "0x605 (log) is from the VCU");
    check(vcu::decode(vcu::kIdLog, bytes, 8).kind == vcu::FrameKind::Unknown,
          "the log is not decoded");

    check(vcu::isVcuBlockFrame(0x600) && vcu::isVcuBlockFrame(0x607), "block is 0x600-0x607");
    check(!vcu::isVcuBlockFrame(0x608) && !vcu::isVcuBlockFrame(0x5FF), "and nothing else");
}

void testNullPayload()
{
    std::printf("A null payload does not dereference\n");

    check(vcu::decode(vcu::kIdState, nullptr, 6).kind == vcu::FrameKind::Unknown,
          "null data returns Unknown");
}

} // namespace

int main()
{
    std::printf("VCU decoder tests\n\n");

    testPedalState();
    testPedalStateIsSevenBytes();
    testError();
    testStateReverseFault();
    testStateForwardCruise();
    testOtherSendersInTheBlock();
    testNullPayload();

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
