#include "VehicleData.h"

#include "BmsLimits.h"
#include "VcuOnePedal.h"

#include <cmath>

namespace {

// No frame for this long and the bus is considered dead.
constexpr int kWatchdogTimeoutMs = 500;

// The motor controller broadcasts its fast frames every 200 ms, so a second
// without one is five missed in a row. The VCU declares it lost after 4 s and
// faults; the dashboard says so sooner.
constexpr int kMotorWatchdogTimeoutMs = 1000;

// The VCU sends its status frames every 100 ms: ten missed in a row.
constexpr int kVcuWatchdogTimeoutMs = 1000;

// GPS frames come from the logger at about 1 Hz; tolerate two missed.
constexpr int kGpsWatchdogTimeoutMs = 3000;

// The VCU shows a refused request for 1 s (10 frames). That is too short to
// read at a glance while driving, so the dashboard keeps it this much longer
// after the last frame carrying it: about 3 s on screen in all.
constexpr int kRefusalHoldMs = 2000;

// The BMS broadcasts far more slowly than the motor controller -- 900 to
// 1100 ms for the frames we decode -- so it gets its own, much longer window.
// 3 s tolerates two consecutive missed frames before the readouts blank.
constexpr int kBmsWatchdogTimeoutMs = 3000;

// The driver reads a 10 s mean rather than instantaneous power. Long enough to
// stop the number twitching, short enough that easing off still shows up.
constexpr int kPowerAverageWindowMs = 10000;

// Below this speed the efficiency figure is meaningless (divide by ~zero).
// Stopped/moving hysteresis, in km/h. Matches the logo gate in SpeedGauge.qml.
constexpr qreal kStoppedBelowKmh = 5.0;
constexpr qreal kMovingAboveKmh = 6.0;

constexpr qreal kEfficiencyMinSpeedKmh = 5.0;

// Matches the smoothing MockBackend.qml used, so the readout behaves the same.
constexpr qreal kEfficiencySmoothing = 0.05;

// NaN-aware. NaN is how this class says "unknown", and every comparison with
// NaN is false -- so a plain |a - b| > eps would report NaN as equal to
// everything, and a value could never become unknown or stop being unknown.
bool differs(qreal a, qreal b)
{
    const bool aNan = std::isnan(a);
    const bool bNan = std::isnan(b);
    if (aNan || bNan)
        return aNan != bNan;
    return std::fabs(a - b) > 1e-9;
}

} // namespace

VehicleData::VehicleData(QObject *parent)
    : QObject(parent)
{
    m_watchdog.setSingleShot(true);
    m_watchdog.setInterval(kWatchdogTimeoutMs);
    connect(&m_watchdog, &QTimer::timeout, this, &VehicleData::onWatchdogTimeout);

    m_motorWatchdog.setSingleShot(true);
    m_motorWatchdog.setInterval(kMotorWatchdogTimeoutMs);
    connect(&m_motorWatchdog, &QTimer::timeout, this, &VehicleData::onMotorWatchdogTimeout);

    m_vcuWatchdog.setSingleShot(true);
    m_vcuWatchdog.setInterval(kVcuWatchdogTimeoutMs);
    connect(&m_vcuWatchdog, &QTimer::timeout, this, &VehicleData::onVcuWatchdogTimeout);

    m_vcuRefusalHold.setSingleShot(true);
    m_vcuRefusalHold.setInterval(kRefusalHoldMs);
    connect(&m_vcuRefusalHold, &QTimer::timeout, this, [this] { setVcuRefusal(0, 0); });

    m_gpsWatchdog.setSingleShot(true);
    m_gpsWatchdog.setInterval(kGpsWatchdogTimeoutMs);
    connect(&m_gpsWatchdog, &QTimer::timeout, this, &VehicleData::onGpsWatchdogTimeout);

    m_bmsWatchdog.setSingleShot(true);
    m_bmsWatchdog.setInterval(kBmsWatchdogTimeoutMs);
    connect(&m_bmsWatchdog, &QTimer::timeout, this, &VehicleData::onBmsWatchdogTimeout);

    // Repeating, not single-shot: the averaged figure republishes every window
    // whether or not anything else has happened.
    m_powerAverageTimer.setInterval(kPowerAverageWindowMs);
    connect(&m_powerAverageTimer, &QTimer::timeout, this, &VehicleData::publishAveragedPower);
    m_powerAverageTimer.start();
}

// ── Averaged power ───────────────────────────────────────────────────────

void VehicleData::publishAveragedPower()
{
    // A mean of the window, not a sample of its final instant. A snapshot could
    // catch a transient spike and hold it on screen for ten seconds, showing a
    // figure that never represented the drive.
    //
    // A window with no samples is unknown, not "the same as last time": if
    // the motor controller went quiet, holding the old mean would leave a
    // plausible number on screen indefinitely.
    const qreal mean = m_powerSamples > 0 ? m_powerSum / m_powerSamples : kUnknown;
    m_powerSum = 0.0;
    m_powerSamples = 0;

    if (differs(m_netPowerAveraged, mean)) {
        m_netPowerAveraged = mean;
        emit netPowerAveragedChanged();
    }
}

bool VehicleData::essLimitsConfigured() const
{
    return bms::limitsConfigured();
}

// ── Derived values ───────────────────────────────────────────────────────

void VehicleData::recomputeDerived()
{
    // NaN while either input is unknown, which is the right answer.
    const qreal power = m_busVoltage * m_busCurrent;
    if (differs(power, m_netPower)) {
        m_netPower = power;
        emit netPowerChanged();
    }

    // Feed the 10 s mean. Every recompute counts, so the average is over
    // samples rather than over time -- close enough while frames arrive at a
    // steady 200 ms, and it needs no timestamps.
    //
    // Only finite samples: one NaN would make the whole window's mean NaN.
    if (std::isfinite(power)) {
        m_powerSum += power;
        ++m_powerSamples;
    }

    // Rolling average of Wh/km. Bus-side, not pack-side: this is what the
    // controller draws, and excludes aux loads and solar input.
    //
    // Never fed a non-finite value: exponential smoothing never forgets, so a
    // single NaN would freeze the readout at "--" for the rest of the day. The
    // comparison against the speed is false for NaN, which covers that input.
    if (m_vehicleSpeed > kEfficiencyMinSpeedKmh && std::isfinite(m_netPower)) {
        const qreal instant = m_netPower / m_vehicleSpeed;
        // Unknown before the first sample; smoothing then starts from 0, as
        // it always has, and the readout shows "--" until it rises above it.
        const qreal from = std::isfinite(m_efficiency) ? m_efficiency : 0.0;
        const qreal next = from + (instant - from) * kEfficiencySmoothing;
        if (differs(next, m_efficiency)) {
            m_efficiency = next;
            emit efficiencyChanged();
        }
    }

    // Stopped, with hysteresis. Deliberately not a single comparison: the UI
    // gates a full-screen alert takeover on this, so a speed hovering on one
    // threshold would flash the whole display on and off. Between the two
    // bounds the previous answer stands.
    const bool wasStopped = m_vehicleStopped;
    if (m_vehicleSpeed < kStoppedBelowKmh)
        m_vehicleStopped = true;
    else if (m_vehicleSpeed > kMovingAboveKmh)
        m_vehicleStopped = false;

    if (m_vehicleStopped != wasStopped)
        emit vehicleStoppedChanged();

    recomputePedalZones();
}

// The VCU's one-pedal zones at the current motor speed. Its own function, not
// part of recomputeDerived's body, because motorValid changing must update it
// too, and calling recomputeDerived from there would feed an extra sample into
// the power average.
void VehicleData::recomputePedalZones()
{
    qreal regenEnd = kUnknown;
    qreal coastEnd = kUnknown;
    if (m_motorValid) {
        const vcu::onepedal::Zones zones = vcu::onepedal::zonesAtRpm(m_motorRpm);
        regenEnd = zones.regenEnd * 100.0;
        coastEnd = zones.coastEnd * 100.0;
    }

    if (differs(m_pedalRegenEnd, regenEnd) || differs(m_pedalCoastEnd, coastEnd)) {
        m_pedalRegenEnd = regenEnd;
        m_pedalCoastEnd = coastEnd;
        emit pedalZonesChanged();
    }
}

// ── CAN watchdog ─────────────────────────────────────────────────────────

void VehicleData::petWatchdog()
{
    if (m_simulated)
        return;

    setCanHealthy(true);
    m_watchdog.start();
}

void VehicleData::onWatchdogTimeout()
{
    setCanHealthy(false);
}

void VehicleData::setCanHealthy(bool v)
{
    if (m_canHealthy == v)
        return;
    m_canHealthy = v;
    emit canHealthyChanged();
}

void VehicleData::setDeviceStatus(DeviceStatus &field, DeviceStatus v,
                                  void (VehicleData::*changed)())
{
    if (field == v)
        return;
    field = v;
    emit (this->*changed)();
}

// ── Motor controller liveness ────────────────────────────────────────────

void VehicleData::petMotorWatchdog()
{
    if (m_simulated)
        return;

    m_motorEverHeard = true;
    setMotorValid(true);
    setDeviceStatus(m_motorStatus, DeviceStatus::Healthy, &VehicleData::motorStatusChanged);
    m_motorWatchdog.start();
}

void VehicleData::onMotorWatchdogTimeout()
{
    // The last readings stay in their properties for the debug screen, but
    // motorValid going false is what blanks them on the race screen.
    setMotorValid(false);
    setDeviceStatus(m_motorStatus, DeviceStatus::Fault, &VehicleData::motorStatusChanged);
}

void VehicleData::setMotorValid(bool v)
{
    if (m_motorValid == v)
        return;
    m_motorValid = v;
    emit motorValidChanged();
    recomputePedalZones();
}

// ── VCU liveness ─────────────────────────────────────────────────────────

void VehicleData::petVcuWatchdog()
{
    if (m_simulated)
        return;

    m_vcuAlive = true;
    m_vcuEverHeard = true;
    m_vcuWatchdog.start();
}

void VehicleData::onVcuWatchdogTimeout()
{
    // Gear and pedal are the VCU's to report. With the VCU silent they are
    // unknown, not "whatever it said last". Its fault and warning codes too:
    // a stale fault would keep a critical alert up naming a cause nobody is
    // reporting any more. The red VCU dot says what is actually known.
    m_vcuAlive = false;
    applyDriveMode(QString());
    setPedalValid(false);
    setOnePedalActive(false);
    setVcuState(-1);
    setVcuCodes(0, 0);
    m_vcuRefusalHold.stop();
    setVcuRefusal(0, 0);
    recomputeVcuStatus();
}

void VehicleData::setVcuCodes(int errorCode, int warningCode)
{
    if (m_vcuErrorCode != errorCode) {
        m_vcuErrorCode = errorCode;
        emit vcuErrorCodeChanged();
    }
    if (m_vcuWarningCode != warningCode) {
        m_vcuWarningCode = warningCode;
        emit vcuWarningCodeChanged();
    }
}

void VehicleData::setVcuRefusal(int request, int reason)
{
    if (m_vcuRefusedRequest == request && m_vcuRefusalReason == reason)
        return;
    m_vcuRefusedRequest = request;
    m_vcuRefusalReason = reason;
    emit vcuRefusalChanged();
}

void VehicleData::recomputeVcuStatus()
{
    if (m_simulated)
        return;

    DeviceStatus status;
    if (!m_vcuAlive)
        status = m_vcuEverHeard ? DeviceStatus::Fault : DeviceStatus::Unknown;
    else if (m_vcuErrorCode != 0 || m_vcuState == vcu::kStateFault)
        // A latched fault means the VCU is commanding zero current.
        status = DeviceStatus::Fault;
    else if ((m_vcuWarningCode & vcu::kWarningsForStatus) != 0)
        // Alive, but holding the car until something happens. See
        // kWarningsForStatus for which warnings count and why.
        status = DeviceStatus::Warning;
    else
        status = DeviceStatus::Healthy;

    setDeviceStatus(m_vcuStatus, status, &VehicleData::vcuStatusChanged);
}

// ── GPS liveness ─────────────────────────────────────────────────────────

void VehicleData::noteGpsFrame()
{
    petWatchdog();
    if (m_simulated)
        return;

    m_gpsEverHeard = true;
    setDeviceStatus(m_gpsStatus, DeviceStatus::Healthy, &VehicleData::gpsStatusChanged);
    m_gpsWatchdog.start();
}

void VehicleData::onGpsWatchdogTimeout()
{
    setDeviceStatus(m_gpsStatus,
                    m_gpsEverHeard ? DeviceStatus::Fault : DeviceStatus::Unknown,
                    &VehicleData::gpsStatusChanged);
}

void VehicleData::noteBusFrame()
{
    petWatchdog();
}

// ── BMS staleness ────────────────────────────────────────────────────────

void VehicleData::petBmsWatchdog()
{
    if (m_simulated)
        return;

    setBmsValid(true);
    setDeviceStatus(m_bmsStatus, DeviceStatus::Healthy, &VehicleData::bmsStatusChanged);
    m_bmsWatchdog.start();
}

void VehicleData::onBmsWatchdogTimeout()
{
    // The BMS went quiet. Blank the readouts rather than leaving the last
    // reading on screen, where it would look like a live measurement, and
    // turn its dot red: it was heard, so this is a loss, not an absence.
    //
    // The readings are cleared too, unlike the motor controller's. When the
    // BMS comes back, bmsValid returns with its first frame, but each reading
    // only with the frame that carries it, up to ~1 s later. Kept, the old
    // values would show (and be judged against the ESS limits) as live in
    // that gap.
    setBmsValid(false);
    setDeviceStatus(m_bmsStatus, DeviceStatus::Fault, &VehicleData::bmsStatusChanged);
    clearBmsReadings();
}

void VehicleData::clearBmsReadings()
{
    const auto clear = [](qreal &field, void (VehicleData::*signal)(), VehicleData *self) {
        if (!std::isnan(field)) {
            field = kUnknown;
            emit (self->*signal)();
        }
    };
    clear(m_cellVoltageMax, &VehicleData::cellVoltageMaxChanged, this);
    clear(m_cellVoltageMin, &VehicleData::cellVoltageMinChanged, this);
    clear(m_packDeltaV, &VehicleData::packDeltaVChanged, this);
    clear(m_netCurrent, &VehicleData::netCurrentChanged, this);
    clear(m_packTemp, &VehicleData::packTempChanged, this);
    clear(m_packTempMin, &VehicleData::packTempMinChanged, this);
    clear(m_stateOfCharge, &VehicleData::stateOfChargeChanged, this);
    recomputeEssFlags();
}

void VehicleData::setBmsValid(bool v)
{
    if (m_bmsValid == v)
        return;
    m_bmsValid = v;
    emit bmsValidChanged();
    recomputeEssFlags();
}

// ── ESS warnings ─────────────────────────────────────────────────────────

void VehicleData::recomputeEssFlags()
{
    int flags = 0;

    // No BMS data means nothing to judge. Every comparison below is also false
    // while the limits are unset, since they are NaN -- so an unconfigured
    // dashboard raises no alert rather than a wrong one.
    if (m_bmsValid) {
        const double vMax = m_cellVoltageMax;
        const double vMin = m_cellVoltageMin;
        const double tMax = m_packTemp;
        const double tMin = m_packTempMin;
        const double amps = std::fabs(static_cast<double>(m_netCurrent));

        if (vMax > bms::kCellVoltageMaxCritical)  flags |= bms::EssCellOverVoltageCritical;
        else if (vMax > bms::kCellVoltageMaxWarning) flags |= bms::EssCellOverVoltageWarning;

        if (vMin < bms::kCellVoltageMinCritical)  flags |= bms::EssCellUnderVoltageCritical;
        else if (vMin < bms::kCellVoltageMinWarning) flags |= bms::EssCellUnderVoltageWarning;

        if (tMax > bms::kCellTempMaxCritical)  flags |= bms::EssCellOverTempCritical;
        else if (tMax > bms::kCellTempMaxWarning) flags |= bms::EssCellOverTempWarning;

        if (tMin < bms::kCellTempMinWarning)
            flags |= bms::EssCellUnderTempWarning;

        if (amps > bms::kPackCurrentCritical)  flags |= bms::EssOverCurrentCritical;
        else if (amps > bms::kPackCurrentWarning) flags |= bms::EssOverCurrentWarning;
    }

    if (m_essFlags != flags) {
        m_essFlags = flags;
        emit essFlagsChanged();
    }
}

// ── BMS ingest ───────────────────────────────────────────────────────────

void VehicleData::applyDecodedBmsFrame(const bms::DecodedFrame &frame)
{
    switch (frame.kind) {
    case bms::FrameKind::CellVoltages: {
        if (differs(m_cellVoltageMax, frame.cellVoltageMax)) {
            m_cellVoltageMax = frame.cellVoltageMax;
            emit cellVoltageMaxChanged();
        }
        if (differs(m_cellVoltageMin, frame.cellVoltageMin)) {
            m_cellVoltageMin = frame.cellVoltageMin;
            emit cellVoltageMinChanged();
        }
        // Cell spread is derived here rather than in QML so there is one
        // definition, as with netPower and efficiency.
        const qreal delta = m_cellVoltageMax - m_cellVoltageMin;
        if (differs(m_packDeltaV, delta)) {
            m_packDeltaV = delta;
            emit packDeltaVChanged();
        }
        break;
    }

    case bms::FrameKind::PackCurrent:
        if (differs(m_netCurrent, frame.packCurrent)) {
            m_netCurrent = frame.packCurrent;
            emit netCurrentChanged();
        }
        break;

    case bms::FrameKind::CellTemps:
        // packTemp is the hottest cell: the safety-relevant one.
        if (differs(m_packTemp, frame.cellTempMax)) {
            m_packTemp = frame.cellTempMax;
            emit packTempChanged();
        }
        if (differs(m_packTempMin, frame.cellTempMin)) {
            m_packTempMin = frame.cellTempMin;
            emit packTempMinChanged();
        }
        // Stored but not shown -- see the property comment.
        if (differs(m_stateOfCharge, frame.stateOfCharge)) {
            m_stateOfCharge = frame.stateOfCharge;
            emit stateOfChargeChanged();
        }
        break;

    case bms::FrameKind::Unknown:
        // Nothing to store, but the frame still proves the bus is alive.
        break;
    }

    petWatchdog();
    petBmsWatchdog();
    recomputeEssFlags();
}

// ── CAN ingest ───────────────────────────────────────────────────────────

void VehicleData::applyDecodedFrame(const ws22::DecodedFrame &frame)
{
    petWatchdog();
    // Every frame in the controller's range, decoded or not: an Unknown kind
    // here is a short frame or one the dashboard does not consume, and either
    // still proves the controller is talking.
    petMotorWatchdog();

    switch (frame.kind) {
    case ws22::FrameKind::Status:
        if (m_limitFlags != frame.limitFlags) {
            m_limitFlags = frame.limitFlags;
            emit limitFlagsChanged();
        }
        if (m_errorFlags != frame.errorFlags) {
            m_errorFlags = frame.errorFlags;
            emit errorFlagsChanged();
        }
        break;

    case ws22::FrameKind::BusMeasurement:
        if (differs(m_busVoltage, frame.busVoltage)) {
            m_busVoltage = frame.busVoltage;
            emit busVoltageChanged();
        }
        if (differs(m_busCurrent, frame.busCurrent)) {
            m_busCurrent = frame.busCurrent;
            emit busCurrentChanged();
        }
        recomputeDerived();
        break;

    case ws22::FrameKind::Velocity:
        if (differs(m_motorRpm, frame.motorRpm)) {
            m_motorRpm = frame.motorRpm;
            emit motorRpmChanged();
        }
        if (differs(m_vehicleSpeed, frame.vehicleSpeed)) {
            m_vehicleSpeed = frame.vehicleSpeed;
            emit vehicleSpeedChanged();
        }
        recomputeDerived();
        break;

    case ws22::FrameKind::Temperature:
        if (differs(m_motorTemp, frame.motorTemp)) {
            m_motorTemp = frame.motorTemp;
            emit motorTempChanged();
        }
        if (differs(m_heatsinkTemp, frame.heatsinkTemp)) {
            m_heatsinkTemp = frame.heatsinkTemp;
            emit heatsinkTempChanged();
        }
        break;

    case ws22::FrameKind::DspTemperature:
        if (differs(m_dspBoardTemp, frame.dspBoardTemp)) {
            m_dspBoardTemp = frame.dspBoardTemp;
            emit dspBoardTempChanged();
        }
        break;

    case ws22::FrameKind::Odometer:
        if (differs(m_odometer, frame.odometerKm)) {
            m_odometer = frame.odometerKm;
            emit odometerChanged();
        }
        if (differs(m_dcBusAmpHours, frame.dcBusAmpHours)) {
            m_dcBusAmpHours = frame.dcBusAmpHours;
            emit dcBusAmpHoursChanged();
        }
        break;

    case ws22::FrameKind::Unknown:
        break;
    }
}

// ── VCU ingest ───────────────────────────────────────────────────────────

void VehicleData::applyDecodedVcuFrame(const vcu::DecodedFrame &frame)
{
    petWatchdog();

    // VCUConfig, DashboardRegen and VCUPedalCommand share the block but are
    // requests TO the VCU from other nodes. They prove the bus is alive and
    // nothing about the VCU.
    if (!frame.fromVcu)
        return;

    petVcuWatchdog();

    switch (frame.kind) {
    case vcu::FrameKind::PedalState:
        setPedalValid((frame.pedalFlags & vcu::AcceleratorOk) != 0);
        applyPedalPercent(frame.accelerator * 100.0);
        break;

    case vcu::FrameKind::Error:
        // Retired v1 bits are dropped here, once: the spec says they never
        // mean anything again, so nothing downstream should have to know.
        setVcuCodes(frame.errorCode & ~vcu::kRetiredFaultBits, frame.warningCode);
        // A refusal is shown from the first frame carrying it until
        // kRefusalHoldMs after the last. NONE frames do not clear it early;
        // the hold timer does.
        if (frame.refusedRequest != vcu::RequestNone) {
            setVcuRefusal(frame.refusedRequest, frame.refusalReason);
            m_vcuRefusalHold.start();
        }
        break;

    case vcu::FrameKind::State:
        // Gear is owned by the VCU. Anything outside the three defined values
        // is shown as unknown rather than guessed at.
        switch (frame.direction) {
        case vcu::kDirectionForward: applyDriveMode(QStringLiteral("D")); break;
        case vcu::kDirectionNeutral: applyDriveMode(QStringLiteral("N")); break;
        case vcu::kDirectionReverse: applyDriveMode(QStringLiteral("R")); break;
        default:                     applyDriveMode(QString());           break;
        }
        setOnePedalActive(frame.mode == vcu::kModeOnePedal);
        setVcuState(frame.state);
        break;

    case vcu::FrameKind::Unknown:
        break;
    }

    recomputeVcuStatus();
}

void VehicleData::applyDriveMode(const QString &v)
{
    if (m_driveMode == v)
        return;
    m_driveMode = v;
    emit driveModeChanged();
}

void VehicleData::applyPedalPercent(qreal percent)
{
    // Clamped rather than trusted: a value outside 0-100 would push the bar's
    // marker outside its track with no visible complaint.
    if (!std::isfinite(percent))
        percent = 0.0;
    else if (percent < 0.0)
        percent = 0.0;
    else if (percent > 100.0)
        percent = 100.0;

    if (differs(m_pedalPercent, percent)) {
        m_pedalPercent = percent;
        emit pedalPercentChanged();
    }
}

void VehicleData::setPedalValid(bool v)
{
    if (m_pedalValid == v)
        return;
    m_pedalValid = v;
    emit pedalValidChanged();
}

void VehicleData::setOnePedalActive(bool v)
{
    if (m_onePedalActive == v)
        return;
    m_onePedalActive = v;
    emit onePedalActiveChanged();
}

void VehicleData::setVcuState(int v)
{
    if (m_vcuState == v)
        return;
    m_vcuState = v;
    emit vcuStateChanged();
}

// ── Source mode ──────────────────────────────────────────────────────────

void VehicleData::setSimulated(bool v)
{
    if (m_simulated == v)
        return;

    m_simulated = v;
    emit simulatedChanged();

    // The simulator fabricates BMS values so UI work is not blocked. On real
    // CAN they stay invalid until a BMS decoder exists.
    if (m_bmsValid != v) {
        m_bmsValid = v;
        emit bmsValidChanged();
    }
    setDeviceStatus(m_bmsStatus, v ? DeviceStatus::Healthy : DeviceStatus::Unknown,
                    &VehicleData::bmsStatusChanged);

    if (v) {
        m_watchdog.stop();
        setCanHealthy(true);
        m_motorWatchdog.stop();
        m_vcuWatchdog.stop();
        m_gpsWatchdog.stop();
    }

    // The simulator stands in for the motor controller and for the VCU's gear
    // and pedal, so both read as present. GPS and telemetry are not simulated
    // and stay grey.
    setMotorValid(v);
    setDeviceStatus(m_motorStatus, v ? DeviceStatus::Healthy : DeviceStatus::Unknown,
                    &VehicleData::motorStatusChanged);
    setDeviceStatus(m_vcuStatus, v ? DeviceStatus::Healthy : DeviceStatus::Unknown,
                    &VehicleData::vcuStatusChanged);
    setPedalValid(v);
    setOnePedalActive(v);
}

// ── Simulator ingest ─────────────────────────────────────────────────────

void VehicleData::setSimulatedMotorState(qreal speedKmh, qreal rpm, qreal voltage, qreal current)
{
    if (differs(m_vehicleSpeed, speedKmh)) {
        m_vehicleSpeed = speedKmh;
        emit vehicleSpeedChanged();
    }
    if (differs(m_motorRpm, rpm)) {
        m_motorRpm = rpm;
        emit motorRpmChanged();
    }
    if (differs(m_busVoltage, voltage)) {
        m_busVoltage = voltage;
        emit busVoltageChanged();
    }
    if (differs(m_busCurrent, current)) {
        m_busCurrent = current;
        emit busCurrentChanged();
    }
    recomputeDerived();
}

void VehicleData::setSimulatedTemps(qreal motor, qreal heatsink, qreal dsp, qreal pack)
{
    if (differs(m_motorTemp, motor)) {
        m_motorTemp = motor;
        emit motorTempChanged();
    }
    if (differs(m_heatsinkTemp, heatsink)) {
        m_heatsinkTemp = heatsink;
        emit heatsinkTempChanged();
    }
    if (differs(m_dspBoardTemp, dsp)) {
        m_dspBoardTemp = dsp;
        emit dspBoardTempChanged();
    }
    if (differs(m_packTemp, pack)) {
        m_packTemp = pack;
        emit packTempChanged();
    }
}

void VehicleData::setSimulatedEnergy(qreal odometerKm, qreal ampHours)
{
    if (differs(m_odometer, odometerKm)) {
        m_odometer = odometerKm;
        emit odometerChanged();
    }
    if (differs(m_dcBusAmpHours, ampHours)) {
        m_dcBusAmpHours = ampHours;
        emit dcBusAmpHoursChanged();
    }
}

void VehicleData::setSimulatedFlags(int errorFlags, int limitFlags)
{
    if (m_errorFlags != errorFlags) {
        m_errorFlags = errorFlags;
        emit errorFlagsChanged();
    }
    if (m_limitFlags != limitFlags) {
        m_limitFlags = limitFlags;
        emit limitFlagsChanged();
    }
}

void VehicleData::setSimulatedBms(qreal netCurrent, qreal packDeltaV, bool fault)
{
    if (differs(m_netCurrent, netCurrent)) {
        m_netCurrent = netCurrent;
        emit netCurrentChanged();
    }
    if (differs(m_packDeltaV, packDeltaV)) {
        m_packDeltaV = packDeltaV;
        emit packDeltaVChanged();
    }
    if (m_bmsFault != fault) {
        m_bmsFault = fault;
        emit bmsFaultChanged();
    }
}

void VehicleData::setSimulatedCells(qreal cellVoltageMin, qreal cellVoltageMax,
                                    qreal cellTempMin, qreal cellTempMax)
{
    if (differs(m_cellVoltageMin, cellVoltageMin)) {
        m_cellVoltageMin = cellVoltageMin;
        emit cellVoltageMinChanged();
    }
    if (differs(m_cellVoltageMax, cellVoltageMax)) {
        m_cellVoltageMax = cellVoltageMax;
        emit cellVoltageMaxChanged();
    }
    if (differs(m_packTempMin, cellTempMin)) {
        m_packTempMin = cellTempMin;
        emit packTempMinChanged();
    }
    if (differs(m_packTemp, cellTempMax)) {
        m_packTemp = cellTempMax;
        emit packTempChanged();
    }
    recomputeEssFlags();
}

void VehicleData::setSimulatedPedal(qreal percent)
{
    applyPedalPercent(percent);
}

// ── Writable from QML ────────────────────────────────────────────────────

void VehicleData::setLeftBlinker(bool v)
{
    if (m_leftBlinker == v)
        return;
    m_leftBlinker = v;
    emit leftBlinkerChanged();
}

void VehicleData::setRightBlinker(bool v)
{
    if (m_rightBlinker == v)
        return;
    m_rightBlinker = v;
    emit rightBlinkerChanged();
}

void VehicleData::setHazardActive(bool v)
{
    // Hazard state is the on-screen proof that the car's indicators are flashing
    // together (BWSC Reg. 2.25.1 and 2.23.12). Announcing it from a
    // keypress on a live bus would assert something about lamps nobody has
    // measured, so writes are accepted only from the simulator. A real source
    // will write through the CAN ingest path, as gear will.
    if (!m_simulated)
        return;
    if (m_hazardActive == v)
        return;
    m_hazardActive = v;
    emit hazardActiveChanged();
}

void VehicleData::setDriveMode(const QString &v)
{
    // Gear is selected elsewhere and announced over CAN; the dashboard only
    // displays it. Keyboard input is development-only fake data, so it is
    // accepted in simulator mode and ignored on a live bus. Enforced here
    // rather than in QML so there is a single authoritative rule.
    if (!m_simulated)
        return;
    if (m_driveMode == v)
        return;
    m_driveMode = v;
    emit driveModeChanged();
}

void VehicleData::setDebugWarningActive(bool v)
{
    if (m_debugWarningActive == v)
        return;
    m_debugWarningActive = v;
    emit debugWarningActiveChanged();
}

void VehicleData::setDebugCriticalActive(bool v)
{
    if (m_debugCriticalActive == v)
        return;
    m_debugCriticalActive = v;
    emit debugCriticalActiveChanged();
}
