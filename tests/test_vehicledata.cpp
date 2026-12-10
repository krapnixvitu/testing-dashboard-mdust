// Regression tests for VehicleData source-ownership rules.
//
// These cover behaviour that is safety-relevant but invisible on screen until
// it is already wrong: which source is allowed to write which value, and what
// the dashboard reports when nothing is reporting at all.

#include "../src/BmsDecoder.h"
#include "../src/BmsLimits.h"
#include "../src/VcuDecoder.h"
#include "../src/VehicleData.h"
#include "../src/WaveSculptorDecoder.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>

#include <cmath>
#include <cstdio>
#include <cstring>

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

void putFloatLe(uint8_t *dst, float value)
{
    uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    dst[0] = static_cast<uint8_t>(bits & 0xFF);
    dst[1] = static_cast<uint8_t>((bits >> 8) & 0xFF);
    dst[2] = static_cast<uint8_t>((bits >> 16) & 0xFF);
    dst[3] = static_cast<uint8_t>((bits >> 24) & 0xFF);
}

void testGearUnknownByDefault()
{
    std::printf("Gear is unknown until something reports it\n");

    VehicleData data;
    // Empty rather than "D": every QML comparison against D/N/R fails, so no
    // letter is highlighted instead of asserting a gear nobody selected.
    check(data.driveMode().isEmpty(), "driveMode starts empty");
}

void testGearWritesRejectedOnLiveBus()
{
    std::printf("Gear writes are rejected on a live bus\n");

    VehicleData data;
    // Not simulated: this instance represents a real CAN session, where gear
    // is announced by the driver-controls computer. A keypress must not be
    // able to desync the readout from what the car is actually doing.
    data.setDriveMode(QStringLiteral("R"));
    check(data.driveMode().isEmpty(), "keyboard cannot set gear on real CAN");
}

void testGearWritesAcceptedInSimulator()
{
    std::printf("Gear writes are accepted in simulator mode\n");

    VehicleData data;
    data.setSimulated(true);

    data.setDriveMode(QStringLiteral("D"));
    check(data.driveMode() == QLatin1String("D"), "simulator can set gear to D");

    data.setDriveMode(QStringLiteral("N"));
    check(data.driveMode() == QLatin1String("N"), "arrow keys still cycle gear");
}

void testHazardWritesRejectedOnLiveBus()
{
    std::printf("Hazard writes are rejected on a live bus\n");

    VehicleData data;
    // Not simulated. The hazard tell-tale is a regulatory verification that
    // the indicators really are flashing; a keypress must not be able to
    // claim that on a car nobody is measuring.
    data.setHazardActive(true);
    check(!data.hazardActive(), "keyboard cannot set hazard on real CAN");
}

void testHazardWritesAcceptedInSimulator()
{
    std::printf("Hazard writes are accepted in simulator mode\n");

    VehicleData data;
    data.setSimulated(true);

    check(!data.hazardActive(), "hazard starts off");

    data.setHazardActive(true);
    check(data.hazardActive(), "simulator can engage hazard");

    data.setHazardActive(false);
    check(!data.hazardActive(), "simulator can clear hazard");
}

void testBmsValidityFollowsSource()
{
    std::printf("BMS validity follows the source\n");

    VehicleData onCan;
    check(!onCan.bmsValid(), "BMS invalid on real CAN");
    check(!onCan.netCurrentValid(), "net current invalid on real CAN");

    VehicleData sim;
    sim.setSimulated(true);
    check(sim.bmsValid(), "BMS values animate in simulator mode");
}

void testBmsValidityFollowsBmsFrames()
{
    std::printf("BMS validity follows BMS frames, not motor controller frames\n");

    VehicleData data;
    check(!data.bmsValid(), "invalid before any BMS frame");

    // A motor controller frame proves the bus is alive but says nothing about
    // the BMS, so it must not validate the pack readouts.
    ws22::DecodedFrame bus;
    bus.kind = ws22::FrameKind::BusMeasurement;
    bus.busVoltage = 120.0f;
    bus.busCurrent = 10.0f;
    data.applyDecodedFrame(bus);
    check(!data.bmsValid(), "a WaveSculptor frame does not validate the BMS");
    check(data.bmsStatus() == VehicleData::DeviceStatus::Unknown, "BMS dot grey before it is heard");

    // A BMS frame the dashboard does not decode (0x103/0x104 are enabled on the
    // BMS) proves the BMS is alive, but carries none of its readings. They must
    // stay unknown, not read as a plausible 0.
    bms::DecodedFrame other;
    other.kind = bms::FrameKind::Unknown;
    data.applyDecodedBmsFrame(other);
    check(data.bmsValid(), "any BMS frame proves the BMS is alive");
    check(data.bmsStatus() == VehicleData::DeviceStatus::Healthy, "BMS dot green once heard");
    check(std::isnan(data.packTemp()) && std::isnan(data.packTempMin()),
          "pack temperatures unknown until their frame arrives, not 0");
    check(std::isnan(data.cellVoltageMin()) && std::isnan(data.cellVoltageMax())
              && std::isnan(data.packDeltaV()),
          "cell voltages unknown until their frame arrives, not 0");
    check(std::isnan(data.netCurrent()), "pack current unknown until its frame arrives");
    check(data.essFlags() == 0, "unknown readings raise no ESS flag");

    bms::DecodedFrame temps;
    temps.kind = bms::FrameKind::CellTemps;
    temps.cellTempMax = 42.0f;
    temps.cellTempMin = 18.0f;
    data.applyDecodedBmsFrame(temps);

    check(data.bmsValid(), "valid once a BMS frame arrives");
    check(std::fabs(data.packTemp() - 42.0) < 1e-6, "packTemp is the hottest cell");
    check(std::fabs(data.packTempMin() - 18.0) < 1e-6, "packTempMin is the coldest cell");
}

void testPackDeltaVIsDerived()
{
    std::printf("Pack delta V is derived from the decoded cell extremes\n");

    VehicleData data;

    bms::DecodedFrame cells;
    cells.kind = bms::FrameKind::CellVoltages;
    cells.cellVoltageMax = 3.700f;
    cells.cellVoltageMin = 3.650f;
    data.applyDecodedBmsFrame(cells);

    check(std::fabs(data.cellVoltageMax() - 3.700) < 1e-6, "highest cell stored");
    check(std::fabs(data.cellVoltageMin() - 3.650) < 1e-6, "lowest cell stored");
    check(std::fabs(data.packDeltaV() - 0.050) < 1e-6, "delta V = max - min");
}

void testEssFlagsStayClearWhileLimitsUnset()
{
    std::printf("No ESS alert can fire while the limits are unset\n");

    // The limits are NaN until someone enters the cell datasheet figures, and
    // every comparison against NaN is false. Absurd readings must therefore
    // still raise nothing: the dashboard cannot judge limits it was never told.
    check(!bms::limitsConfigured(), "limits start unconfigured");

    VehicleData data;

    bms::DecodedFrame cells;
    cells.kind = bms::FrameKind::CellVoltages;
    cells.cellVoltageMax = 9.9f;    // far above any real cell
    cells.cellVoltageMin = 0.1f;    // far below any real cell
    data.applyDecodedBmsFrame(cells);

    bms::DecodedFrame temps;
    temps.kind = bms::FrameKind::CellTemps;
    temps.cellTempMax = 200.0f;
    temps.cellTempMin = -80.0f;
    data.applyDecodedBmsFrame(temps);

    bms::DecodedFrame amps;
    amps.kind = bms::FrameKind::PackCurrent;
    amps.packCurrent = 5000.0f;
    data.applyDecodedBmsFrame(amps);

    check(data.bmsValid(), "the readings are live");
    check(data.essFlags() == 0, "essFlags stays clear with unset limits");
    check(!data.essLimitsConfigured(), "and the UI can see why");
}

void testCanHealthStartsUnhealthy()
{
    std::printf("CAN health reflects real traffic\n");

    VehicleData data;
    // Nothing has arrived yet, so the footer dot must not claim a healthy bus.
    check(!data.canHealthy(), "unhealthy before the first frame");

    ws22::DecodedFrame frame;
    frame.kind = ws22::FrameKind::BusMeasurement;
    frame.busVoltage = 120.0f;
    frame.busCurrent = 10.0f;
    data.applyDecodedFrame(frame);

    check(data.canHealthy(), "healthy once a frame arrives");

    VehicleData sim;
    sim.setSimulated(true);
    check(sim.canHealthy(), "simulator reports a healthy bus");
}

void testDerivedPowerFromBusFrame()
{
    std::printf("Derived values track decoded frames\n");

    VehicleData data;

    uint8_t bytes[8];
    putFloatLe(bytes + 0, 120.0f);
    putFloatLe(bytes + 4, 10.0f);
    data.applyDecodedFrame(ws22::decode(ws22::kIdBusMeasurement, bytes, 8));

    check(std::fabs(data.busVoltage() - 120.0) < 1e-6, "busVoltage applied");
    check(std::fabs(data.netPower() - 1200.0) < 1e-6, "netPower = V * I");
}

// The full-screen critical takeover is gated on this, so a single threshold
// would strobe the whole display on and off whenever the speed sat on it. The
// held band is the point of the test, not an implementation detail.
void testVehicleStoppedHysteresis()
{
    VehicleData data;
    data.setSimulated(true);

    check(data.vehicleStopped(), "stopped before any speed is reported");

    data.setSimulatedMotorState(20.0, 0.0, 120.0, 1.0);
    check(!data.vehicleStopped(), "moving at 20 km/h");

    // Coming down through the band: must stay moving until below 5.
    data.setSimulatedMotorState(5.5, 0.0, 120.0, 1.0);
    check(!data.vehicleStopped(), "still moving at 5.5 while slowing");

    data.setSimulatedMotorState(4.9, 0.0, 120.0, 1.0);
    check(data.vehicleStopped(), "stopped below 5");

    // Going back up through the band: must stay stopped until above 6.
    data.setSimulatedMotorState(5.5, 0.0, 120.0, 1.0);
    check(data.vehicleStopped(), "still stopped at 5.5 while pulling away");

    data.setSimulatedMotorState(6.1, 0.0, 120.0, 1.0);
    check(!data.vehicleStopped(), "moving above 6");
}

// Lets the single-shot watchdogs run. They are real QTimers, so the only
// honest test of a timeout is to wait past it.
void waitMs(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

vcu::DecodedFrame vcuStateFrame(int8_t direction, int8_t mode = vcu::kModeOnePedal,
                                int8_t state = vcu::kStateRunning)
{
    const uint8_t bytes[8] = {static_cast<uint8_t>(direction), static_cast<uint8_t>(mode),
                              static_cast<uint8_t>(state), 20, 0, 0, 0, 0};
    return vcu::decode(vcu::kIdState, bytes, vcu::kDlcState);
}

void testMotorReadingsUnknownUntilHeard()
{
    std::printf("Motor controller readings are unknown until heard\n");

    VehicleData data;
    // NaN, not 0: a 0 km/h or 0 degC before the controller has said anything
    // is the plausible-but-wrong number the project is designed against.
    check(std::isnan(data.vehicleSpeed()), "speed starts unknown");
    check(std::isnan(data.busVoltage()), "bus voltage starts unknown");
    check(std::isnan(data.motorTemp()), "motor temp starts unknown");
    check(std::isnan(data.netPower()), "net power starts unknown");
    check(std::isnan(data.netPowerAveraged()), "averaged power starts unknown");
    check(std::isnan(data.odometer()), "odometer starts unknown");
    check(!data.motorValid(), "motor controller not valid before any frame");
    check(data.motorStatus() == VehicleData::DeviceStatus::Unknown, "MOTOR dot grey");
}

void testDriveCommandDoesNotKeepMotorAlive()
{
    std::printf("Only the motor controller's own frames keep it alive\n");

    VehicleData data;
    // The VCU's drive command (0x501) arrives every 10 ms whether the motor
    // controller is alive or not. It used to hold the MOTOR dot green.
    data.noteBusFrame();
    check(data.canHealthy(), "the bus is alive");
    check(!data.motorValid(), "but that says nothing about the controller");
    check(data.motorStatus() == VehicleData::DeviceStatus::Unknown, "MOTOR dot stays grey");

    // A short or unconsumed frame from the controller's range still counts.
    data.applyDecodedFrame(ws22::DecodedFrame{});
    check(data.motorValid(), "any controller-range frame proves it alive");
    check(data.motorStatus() == VehicleData::DeviceStatus::Healthy, "MOTOR dot green");
}

void testNonFiniteKeptOutOfAverages()
{
    std::printf("A NaN from the controller stays unknown and poisons nothing\n");

    VehicleData data;

    uint8_t bytes[8];
    putFloatLe(bytes + 0, 120.0f);
    putFloatLe(bytes + 4, 10.0f);
    data.applyDecodedFrame(ws22::decode(ws22::kIdBusMeasurement, bytes, 8));
    check(std::fabs(data.netPower() - 1200.0) < 1e-6, "finite power first");

    putFloatLe(bytes + 0, std::nanf(""));
    data.applyDecodedFrame(ws22::decode(ws22::kIdBusMeasurement, bytes, 8));
    // differs() used to report NaN as equal to everything, so the old 120 V
    // silently stayed on screen.
    check(std::isnan(data.busVoltage()), "NaN voltage replaces the old reading");
    check(std::isnan(data.netPower()), "power unknown while voltage is");

    putFloatLe(bytes + 0, 120.0f);
    data.applyDecodedFrame(ws22::decode(ws22::kIdBusMeasurement, bytes, 8));
    check(std::fabs(data.netPower() - 1200.0) < 1e-6, "and recovers on the next good frame");
}

void testGearFromVcuState()
{
    std::printf("Gear comes from VCUState\n");

    VehicleData data;
    data.applyDecodedVcuFrame(vcuStateFrame(vcu::kDirectionForward));
    check(data.driveMode() == QLatin1String("D"), "forward is D");
    data.applyDecodedVcuFrame(vcuStateFrame(vcu::kDirectionNeutral));
    check(data.driveMode() == QLatin1String("N"), "neutral is N");
    data.applyDecodedVcuFrame(vcuStateFrame(vcu::kDirectionReverse));
    check(data.driveMode() == QLatin1String("R"), "reverse is R");
    data.applyDecodedVcuFrame(vcuStateFrame(7));
    check(data.driveMode().isEmpty(), "an undefined direction is unknown, not guessed");

    // The keyboard still cannot override the VCU on a live bus.
    data.applyDecodedVcuFrame(vcuStateFrame(vcu::kDirectionForward));
    data.setDriveMode(QStringLiteral("R"));
    check(data.driveMode() == QLatin1String("D"), "keyboard cannot override the VCU");

    check(data.onePedalActive(), "one-pedal mode reported");
    data.applyDecodedVcuFrame(vcuStateFrame(vcu::kDirectionForward, vcu::kModeCurrentControl));
    check(!data.onePedalActive(), "current control is not one-pedal");
    check(data.vcuStatus() == VehicleData::DeviceStatus::Healthy, "VCU dot green");
}

void testPedalFromVcu()
{
    std::printf("Pedal position comes from VCUPedalState\n");

    VehicleData data;
    check(!data.pedalValid(), "pedal invalid before any frame");

    // 50 %, ACCELERATOR_OK set.
    const uint8_t ok[8] = {0x88, 0x13, 0, 0, 0, 0, vcu::AcceleratorOk, 0};
    data.applyDecodedVcuFrame(vcu::decode(vcu::kIdPedalState, ok, vcu::kDlcPedalState));
    check(data.pedalValid(), "valid with ACCELERATOR_OK");
    check(std::fabs(data.pedalPercent() - 50.0) < 1e-3, "5000 raw is 50 %");

    // The VCU sends 0 while the accelerator is faulty. That 0 must not be
    // shown: on the bar it would read as full regen.
    const uint8_t faulty[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    data.applyDecodedVcuFrame(vcu::decode(vcu::kIdPedalState, faulty, vcu::kDlcPedalState));
    check(!data.pedalValid(), "invalid without ACCELERATOR_OK");
}

void testVcuStatusFromFrames()
{
    std::printf("VCU dot follows the VCU's own frames and faults\n");

    VehicleData data;
    check(data.vcuStatus() == VehicleData::DeviceStatus::Unknown, "grey before any frame");

    // VCUConfig comes from the physical driver dashboard, not the VCU.
    const uint8_t cfg[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    data.applyDecodedVcuFrame(vcu::decode(vcu::kIdConfig, cfg, 5));
    check(data.vcuStatus() == VehicleData::DeviceStatus::Unknown,
          "another node's frame in the block does not light the VCU dot");
    check(data.canHealthy(), "but it does prove the bus is alive");

    const uint8_t fault[8] = {0x00, 0x01, 0x00, 0x01, 0, 0, 0, 0};  // TIMEOUT latched
    data.applyDecodedVcuFrame(vcu::decode(vcu::kIdError, fault, vcu::kDlcError));
    check(data.vcuStatus() == VehicleData::DeviceStatus::Fault, "a latched fault is red");
    check(data.vcuErrorCode() == 0x0100, "error code kept for the debug screen");

    const uint8_t waiting[8] = {0, 0, 0, 0, 0x20, 0, 0, 0};  // WAIT_NEUTRAL warning only
    data.applyDecodedVcuFrame(vcu::decode(vcu::kIdError, waiting, vcu::kDlcError));
    check(data.vcuStatus() == VehicleData::DeviceStatus::Warning,
          "waiting for Neutral is amber: the VCU is holding the car");

    // warning_code is bytes 4-5, little endian. BUS_CURRENT_LIMIT is bit 3,
    // REGEN_NOT_HEARD bit 10: the car drives normally with either.
    const uint8_t limiting[8] = {0, 0, 0, 0, 0x08, 0x04, 0, 0};
    data.applyDecodedVcuFrame(vcu::decode(vcu::kIdError, limiting, vcu::kDlcError));
    check(data.vcuStatus() == VehicleData::DeviceStatus::Healthy,
          "a current limit or a missing regen limit is not amber");
    check(data.vcuWarningCode() == 0x0408, "but both stay readable for the debug screen");

    // Bit 1 was NOT_STATIONARY in interface v1; v2 retired it.
    const uint8_t retired[8] = {0x02, 0x00, 0, 0, 0, 0, 0, 0};
    data.applyDecodedVcuFrame(vcu::decode(vcu::kIdError, retired, vcu::kDlcError));
    check(data.vcuErrorCode() == 0, "retired fault bits are dropped");
    check(data.vcuStatus() == VehicleData::DeviceStatus::Healthy, "and do not turn the dot red");

    const uint8_t faultAndWaiting[8] = {0x00, 0x02, 0x00, 0x02, 0x20, 0, 0, 0};
    data.applyDecodedVcuFrame(vcu::decode(vcu::kIdError, faultAndWaiting, vcu::kDlcError));
    check(data.vcuStatus() == VehicleData::DeviceStatus::Fault, "a fault outranks a warning");

    data.applyDecodedVcuFrame(vcu::decode(vcu::kIdError, limiting, vcu::kDlcError));
    data.applyDecodedVcuFrame(vcuStateFrame(vcu::kDirectionNeutral, vcu::kModeOnePedal,
                                            vcu::kStateFault));
    check(data.vcuStatus() == VehicleData::DeviceStatus::Fault, "the FAULT state is red");
}

void testVcuRefusalHeld()
{
    std::printf("A refused request is held long enough to read\n");

    VehicleData data;
    // DIRECTION refused because MOVING: bytes 6-7.
    const uint8_t refused[8] = {0, 0, 0, 0, 0, 0, vcu::RequestDirection, vcu::ReasonMoving};
    const uint8_t none[8] = {0, 0, 0, 0, 0, 0, 0, 0};

    data.applyDecodedVcuFrame(vcu::decode(vcu::kIdError, refused, vcu::kDlcError));
    check(data.vcuRefusedRequest() == vcu::RequestDirection, "refused request shown");
    check(data.vcuRefusalReason() == vcu::ReasonMoving, "with its reason");
    check(data.vcuStatus() == VehicleData::DeviceStatus::Healthy, "a refusal is not a fault");

    // The VCU goes back to NONE after 1 s. Keep it alive with NONE frames and
    // check the refusal outlives them.
    for (int i = 0; i < 3; ++i) {
        waitMs(600);
        data.applyDecodedVcuFrame(vcu::decode(vcu::kIdError, none, vcu::kDlcError));
    }
    check(data.vcuRefusedRequest() == vcu::RequestDirection,
          "still shown 1.8 s later, after NONE frames");

    waitMs(600);
    data.applyDecodedVcuFrame(vcu::decode(vcu::kIdError, none, vcu::kDlcError));
    check(data.vcuRefusedRequest() == vcu::RequestNone, "cleared once the hold runs out");
    check(data.vcuRefusalReason() == vcu::ReasonNone, "reason cleared with it");
}

void testWatchdogsExpire()
{
    std::printf("Devices that go quiet read as lost, and their data as unknown\n");

    VehicleData data;
    uint8_t bytes[8];
    putFloatLe(bytes + 0, 0.0f);
    putFloatLe(bytes + 4, 10.0f);  // 36 km/h
    data.applyDecodedFrame(ws22::decode(ws22::kIdVelocity, bytes, 8));
    data.applyDecodedVcuFrame(vcuStateFrame(vcu::kDirectionForward));
    const uint8_t ok[8] = {0x88, 0x13, 0, 0, 0, 0, vcu::AcceleratorOk, 0};
    data.applyDecodedVcuFrame(vcu::decode(vcu::kIdPedalState, ok, vcu::kDlcPedalState));
    // A latched PEDAL_SENSOR fault and a refusal, both of which must go with
    // the VCU rather than outlive it as a stale alert.
    const uint8_t fault[8] = {0x00, 0x02, 0x00, 0x02, 0, 0, vcu::RequestReset,
                              vcu::ReasonFaultActive};
    data.applyDecodedVcuFrame(vcu::decode(vcu::kIdError, fault, vcu::kDlcError));
    data.noteGpsFrame();
    bms::DecodedFrame pack;
    pack.kind = bms::FrameKind::CellTemps;
    pack.cellTempMax = 35.0f;
    pack.cellTempMin = 30.0f;
    data.applyDecodedBmsFrame(pack);

    check(data.vcuErrorCode() == 0x0200 && data.vcuRefusedRequest() == vcu::RequestReset,
          "VCU fault and refusal present before the wait");
    check(data.motorValid() && data.pedalValid(), "all live before the wait");
    check(data.gpsStatus() == VehicleData::DeviceStatus::Healthy, "GPS dot green");

    waitMs(1300);

    check(!data.motorValid(), "motor controller lost after a second");
    check(data.motorStatus() == VehicleData::DeviceStatus::Fault, "MOTOR dot red once lost");
    check(std::fabs(data.vehicleSpeed() - 36.0) < 1e-3,
          "last speed kept for the debug screen (the race screen blanks it)");
    check(data.vcuStatus() == VehicleData::DeviceStatus::Fault, "VCU dot red once lost");
    check(data.driveMode().isEmpty(), "gear unknown once the VCU is lost");
    check(!data.pedalValid(), "pedal invalid once the VCU is lost");
    check(data.vcuErrorCode() == 0 && data.vcuWarningCode() == 0,
          "VCU codes cleared once it is lost: no stale fault alert");
    check(data.vcuRefusedRequest() == 0, "refusal cleared once the VCU is lost");
    check(!data.canHealthy(), "bus unhealthy with nothing arriving");
    check(std::isnan(data.pedalRegenEnd()) && std::isnan(data.pedalCoastEnd()),
          "pedal zones unknown once the motor controller is lost");

    check(data.bmsValid() && data.bmsStatus() == VehicleData::DeviceStatus::Healthy,
          "BMS still live at 1.3 s: it gets a longer window");

    waitMs(2000);
    check(data.gpsStatus() == VehicleData::DeviceStatus::Fault, "GPS lost after 3 s");
    check(!data.bmsValid(), "BMS lost after 3 s");
    check(data.bmsStatus() == VehicleData::DeviceStatus::Fault,
          "BMS dot red once lost, not grey like a BMS never fitted");
    check(std::isnan(data.packTemp()),
          "BMS readings cleared once lost, so none returns as live before its frame");
}

// The pedal bar's zones are the VCU's, at the motor's speed. Expected values
// are worked by hand from vehicle_config.hpp (wheel radius 0.274 m, so
// 9.681 rpm per km/h) rather than through the header's own rpmToKmh, so a
// wrong conversion in the copy fails here.
void testPedalZonesFollowVcuCurve()
{
    std::printf("Pedal zones follow the VCU's one-pedal curve\n");

    VehicleData data;
    check(std::isnan(data.pedalRegenEnd()) && std::isnan(data.pedalCoastEnd()),
          "zones unknown before the motor controller is heard");

    auto atRpm = [&data](float rpm) {
        uint8_t bytes[8];
        putFloatLe(bytes + 0, rpm);
        // Vehicle velocity deliberately 0: the VCU works from rpm, so must this.
        putFloatLe(bytes + 4, 0.0f);
        data.applyDecodedFrame(ws22::decode(ws22::kIdVelocity, bytes, 8));
    };
    auto near = [](double a, double b) { return std::fabs(a - b) < 0.05; };

    atRpm(0.0f);
    check(data.pedalRegenEnd() == 0.0 && data.pedalCoastEnd() == 0.0,
          "stopped: no regen, no coast -- any pedal drives");

    atRpm(19.36f); // 2 km/h
    check(data.pedalRegenEnd() == 0.0 && data.pedalCoastEnd() == 0.0,
          "below 3 km/h: still all drive");

    atRpm(38.72f); // 4 km/h
    check(data.pedalRegenEnd() == 0.0 && near(data.pedalCoastEnd(), 5.0),
          "4 km/h: coast band half open (0-5 %), no regen yet");

    atRpm(72.61f); // 7.5 km/h
    check(near(data.pedalRegenEnd(), 12.5) && near(data.pedalCoastEnd(), 22.5),
          "7.5 km/h: regen half grown (0-12.5 %), coast full width above it");

    atRpm(200.0f); // 20.7 km/h
    check(near(data.pedalRegenEnd(), 25.0) && near(data.pedalCoastEnd(), 35.0),
          "above 10 km/h: the full-speed zones, regen 25 % and coast to 35 %");

    atRpm(-72.61f);
    check(near(data.pedalRegenEnd(), 12.5) && near(data.pedalCoastEnd(), 22.5),
          "sign of rpm ignored, as the VCU takes |rpm|");
}

void testSimulatorStandsInForMotorAndVcu()
{
    std::printf("The simulator stands in for the controller and the VCU\n");

    VehicleData sim;
    sim.setSimulated(true);
    check(sim.motorValid(), "motor valid");
    check(sim.motorStatus() == VehicleData::DeviceStatus::Healthy, "MOTOR dot green");
    check(sim.vcuStatus() == VehicleData::DeviceStatus::Healthy, "VCU dot green");
    check(sim.pedalValid() && sim.onePedalActive(), "pedal bar can show");
    check(sim.gpsStatus() == VehicleData::DeviceStatus::Unknown, "GPS not simulated, stays grey");
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    std::printf("VehicleData tests\n\n");

    testGearUnknownByDefault();
    testGearWritesRejectedOnLiveBus();
    testGearWritesAcceptedInSimulator();
    testHazardWritesRejectedOnLiveBus();
    testHazardWritesAcceptedInSimulator();
    testBmsValidityFollowsSource();
    testBmsValidityFollowsBmsFrames();
    testPackDeltaVIsDerived();
    testEssFlagsStayClearWhileLimitsUnset();
    testCanHealthStartsUnhealthy();
    testDerivedPowerFromBusFrame();
    testVehicleStoppedHysteresis();
    testMotorReadingsUnknownUntilHeard();
    testDriveCommandDoesNotKeepMotorAlive();
    testNonFiniteKeptOutOfAverages();
    testGearFromVcuState();
    testPedalFromVcu();
    testVcuStatusFromFrames();
    testVcuRefusalHeld();
    testPedalZonesFollowVcuCurve();
    testSimulatorStandsInForMotorAndVcu();
    testWatchdogsExpire();

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
