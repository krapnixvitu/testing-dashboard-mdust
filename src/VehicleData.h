#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

#include <limits>

#include "BmsDecoder.h"
#include "VcuDecoder.h"
#include "WaveSculptorDecoder.h"

// Single backend exposed to QML as `backend`.
//
// Property names match the retired MockBackend.qml exactly so QML bindings
// did not need to change. Data arrives either from SocketCanReader (real CAN)
// or VehicleSimulator (mock); neither this class nor QML knows which.
class VehicleData : public QObject
{
    Q_OBJECT

public:
    // Liveness of a device on the bus, as shown by the footer dots.
    //
    // An enum rather than a bool because the colour semantics are still being
    // decided: some devices will likely want an amber state of their own, and
    // that should not require reshaping the data model to add.
    enum class DeviceStatus {
        Unknown = 0,   // no source, or nothing heard from it -- renders grey
        Healthy,
        Warning,
        Fault,
    };
    Q_ENUM(DeviceStatus)

private:

    // Every motor-controller reading below starts as NaN, meaning "never
    // heard", and the controller itself sends NaN when it does not know. QML
    // renders a non-finite value as "--". It used to start at 0, which put
    // 0 km/h, 0 V and 0 degC on screen before the controller had said anything.
    // A stale reading after the controller goes quiet is kept for debugging,
    // but motorValid goes false and the race screen blanks it.

    // ── Motor controller liveness ──
    // True while a frame from the motor controller's own range (0x400-0x41F)
    // has arrived within the last second. NOT canHealthy: the VCU's drive
    // command reaches the bus every 10 ms whether the controller is alive or
    // not, so "any frame" says nothing about the controller.
    Q_PROPERTY(bool motorValid READ motorValid NOTIFY motorValidChanged)
    // The footer's MOTOR dot: Unknown before the first frame, Healthy while
    // motorValid, Fault once it has gone quiet.
    Q_PROPERTY(DeviceStatus motorStatus READ motorStatus NOTIFY motorStatusChanged)

    // ── From CAN: velocity (0x403) ──
    Q_PROPERTY(qreal vehicleSpeed READ vehicleSpeed NOTIFY vehicleSpeedChanged)
    Q_PROPERTY(qreal motorRpm READ motorRpm NOTIFY motorRpmChanged)

    // ── From CAN: bus (0x402) ──
    Q_PROPERTY(qreal busVoltage READ busVoltage NOTIFY busVoltageChanged)
    Q_PROPERTY(qreal busCurrent READ busCurrent NOTIFY busCurrentChanged)

    // ── Derived from bus data ──
    Q_PROPERTY(qreal netPower READ netPower NOTIFY netPowerChanged)
    // Rolling mean of netPower over the last 10 s, republished every 10 s. What
    // the driver reads: instantaneous power is too twitchy to act on, and a
    // snapshot could freeze a transient spike on screen for ten seconds.
    Q_PROPERTY(qreal netPowerAveraged READ netPowerAveraged NOTIFY netPowerAveragedChanged)
    Q_PROPERTY(qreal efficiency READ efficiency NOTIFY efficiencyChanged)

    // ── From CAN: temperatures (0x40B, 0x40C) ──
    Q_PROPERTY(qreal motorTemp READ motorTemp NOTIFY motorTempChanged)
    Q_PROPERTY(qreal heatsinkTemp READ heatsinkTemp NOTIFY heatsinkTempChanged)
    Q_PROPERTY(qreal dspBoardTemp READ dspBoardTemp NOTIFY dspBoardTempChanged)

    // ── From CAN: odometer & energy (0x40E) ──
    Q_PROPERTY(qreal odometer READ odometer NOTIFY odometerChanged)
    Q_PROPERTY(qreal dcBusAmpHours READ dcBusAmpHours NOTIFY dcBusAmpHoursChanged)

    // ── From CAN: status (0x401) ──
    Q_PROPERTY(int errorFlags READ errorFlags NOTIFY errorFlagsChanged)
    Q_PROPERTY(int limitFlags READ limitFlags NOTIFY limitFlagsChanged)

    // Speed-derived. True when the car is stopped or nearly so, with 5/6 km/h
    // hysteresis: true below 5, false above 6, holding state in between.
    //
    // Two thresholds rather than one because a speed reading sitting on a single
    // boundary jitters across it, and the UI gates a full-screen alert takeover
    // on this -- a single threshold would strobe the whole display on and off.
    // Same reasoning as the logo gate in SpeedGauge.qml.
    Q_PROPERTY(bool vehicleStopped READ vehicleStopped NOTIFY vehicleStoppedChanged)

    // ── Bus health watchdog ──
    Q_PROPERTY(bool canHealthy READ canHealthy NOTIFY canHealthyChanged)

    // ── BMS-sourced (Lithium Balance, extended IDs 0x100-0x102) ──
    // `*Valid` gates the UI so a silent BMS reads as "unknown" rather than as a
    // healthy zero. bmsValid follows a 3 s staleness timer of its own: the BMS
    // broadcasts every 900-1100 ms, far slower than the motor controller, so it
    // cannot share the 500 ms canHealthy watchdog.
    Q_PROPERTY(qreal netCurrent READ netCurrent NOTIFY netCurrentChanged)
    Q_PROPERTY(bool netCurrentValid READ netCurrentValid NOTIFY bmsValidChanged)
    Q_PROPERTY(qreal packTemp READ packTemp NOTIFY packTempChanged)
    Q_PROPERTY(qreal packTempMin READ packTempMin NOTIFY packTempMinChanged)
    Q_PROPERTY(qreal cellVoltageMax READ cellVoltageMax NOTIFY cellVoltageMaxChanged)
    Q_PROPERTY(qreal cellVoltageMin READ cellVoltageMin NOTIFY cellVoltageMinChanged)
    Q_PROPERTY(qreal packDeltaV READ packDeltaV NOTIFY packDeltaVChanged)
    Q_PROPERTY(bool bmsFault READ bmsFault NOTIFY bmsFaultChanged)
    Q_PROPERTY(bool bmsValid READ bmsValid NOTIFY bmsValidChanged)
    // The BMS footer dot: Unknown (grey) before its first frame, Healthy while
    // it reports, Fault (red) once heard and then quiet for 3 s -- the same
    // rule as MOTOR and VCU. bmsValid alone could not tell "never fitted" from
    // "lost mid-drive", so a lost BMS used to turn its dot grey.
    Q_PROPERTY(DeviceStatus bmsStatus READ bmsStatus NOTIFY bmsStatusChanged)
    // Decoded but not displayed: the BMS's SoC output is faulty and under
    // investigation, so the battery readout still derives a percentage from
    // voltage. When the BMS is fixed, rebind InfoBar to this.
    Q_PROPERTY(qreal stateOfCharge READ stateOfCharge NOTIFY stateOfChargeChanged)

    // ── Other devices on the bus ──
    // VCU: from its own status frames (0x600, 0x603-0x605). Unknown before the
    // first one; Fault while it reports a latched fault or the FAULT state, or
    // once it has been quiet for a second; Warning while it is holding the car
    // (vcu::kWarningsForStatus: waiting for Neutral, pedal release, standstill,
    // the motor controller or a pedal signal); Healthy -- ready to drive --
    // otherwise.
    Q_PROPERTY(DeviceStatus vcuStatus READ vcuStatus NOTIFY vcuStatusChanged)
    // GPS: liveness of the logger's GPS frames (0x708-0x70A, ~1 Hz) only. Not
    // whether it has a fix -- nothing decodes the HDOP yet.
    Q_PROPERTY(DeviceStatus gpsStatus READ gpsStatus NOTIFY gpsStatusChanged)
    // Telemetry: no source.
    Q_PROPERTY(DeviceStatus telemetryStatus READ telemetryStatus NOTIFY telemetryStatusChanged)

    // ── From the VCU (0x603, 0x604): raw, for the debug screen ──
    // VCUState.state (0 startup, 1 running, 2 parked, 3 pit limiter, 4 fault),
    // -1 when unknown. Error and warning codes are the last ones received, and
    // zero while the VCU is silent; the bits are vcu::FaultBit and
    // vcu::WarningBit. A non-zero error code is a race-screen critical alert.
    Q_PROPERTY(int vcuState READ vcuState NOTIFY vcuStateChanged)
    Q_PROPERTY(int vcuErrorCode READ vcuErrorCode NOTIFY vcuErrorCodeChanged)
    Q_PROPERTY(int vcuWarningCode READ vcuWarningCode NOTIFY vcuWarningCodeChanged)
    // The latest driver request the VCU refused (vcu::RefusedRequest) and why
    // (vcu::RefusalReason), 0 when none. The VCU holds a refusal for 1 s; this
    // holds it kRefusalHoldMs longer so the driver has time to read it.
    Q_PROPERTY(int vcuRefusedRequest READ vcuRefusedRequest NOTIFY vcuRefusalChanged)
    Q_PROPERTY(int vcuRefusalReason READ vcuRefusalReason NOTIFY vcuRefusalChanged)

    // ── ESS warnings (BWSC Reg. 2.25.1; limits per Reg. 2.5.5-2.5.6) ──
    // Bitfield of bms::EssFlag, masked in QML the way errorFlags already is.
    // Stays zero while the limits in BmsLimits.h are unset, which is what
    // essLimitsConfigured reports.
    Q_PROPERTY(int essFlags READ essFlags NOTIFY essFlagsChanged)
    Q_PROPERTY(bool essLimitsConfigured READ essLimitsConfigured CONSTANT)

    // ── Driver inputs: keyboard for now, GPIO or CAN device later ──
    Q_PROPERTY(bool leftBlinker READ leftBlinker WRITE setLeftBlinker NOTIFY leftBlinkerChanged)
    Q_PROPERTY(bool rightBlinker READ rightBlinker WRITE setRightBlinker NOTIFY rightBlinkerChanged)
    // Hazard: all indicators flashing together (BWSC Reg. 2.23.12). Mandatory on
    // screen under BWSC Reg. 2.25.1, so it is guarded like gear rather than freely
    // writable -- see setHazardActive().
    Q_PROPERTY(bool hazardActive READ hazardActive WRITE setHazardActive NOTIFY hazardActiveChanged)
    // "D", "N", "R", or empty when unknown. On a live bus it comes from
    // VCUState.direction (0x604) and empties again if the VCU goes quiet; the
    // QML write is accepted only in simulator mode (see setDriveMode()).
    Q_PROPERTY(QString driveMode READ driveMode WRITE setDriveMode NOTIFY driveModeChanged)
    // Accelerator travel, 0-100 %, as the VCU is using it (VCUPedalState,
    // 0x600). Read-only by design: there is deliberately no WRITE accessor, so
    // QML cannot fabricate a pedal position the way keyboard input fabricates
    // gear. The only writers are the simulator and the CAN ingest path.
    Q_PROPERTY(qreal pedalPercent READ pedalPercent NOTIFY pedalPercentChanged)
    // False until the VCU reports the accelerator healthy (ACCELERATOR_OK).
    // While the input is faulty the VCU sends 0 -- which on the pedal bar
    // would read as "full regen" -- so the bar is hidden instead.
    Q_PROPERTY(bool pedalValid READ pedalValid NOTIFY pedalValidChanged)
    // The VCU is in one-pedal drive (VCUState.mode CUSTOM_CONTROL). The pedal
    // bar's zones describe that mode only; in current, velocity or cruise
    // control they would be drawing a scale that does not apply.
    Q_PROPERTY(bool onePedalActive READ onePedalActive NOTIFY onePedalActiveChanged)
    // Where the VCU's one-pedal zones are at the current motor speed, as
    // percent of pedal travel: regen below pedalRegenEnd, coast up to
    // pedalCoastEnd, drive above. They move: at 10 km/h and up they are 25 and
    // 35, and they shrink to 0 as the car slows to a stop. A copy of the VCU's
    // curve (src/VcuOnePedal.h), fed from the motor controller's rpm as the
    // VCU is. NaN while the motor controller is silent -- an unknown speed is
    // an unknown curve, so the bar draws no zones rather than the wrong ones.
    Q_PROPERTY(qreal pedalRegenEnd READ pedalRegenEnd NOTIFY pedalZonesChanged)
    Q_PROPERTY(qreal pedalCoastEnd READ pedalCoastEnd NOTIFY pedalZonesChanged)

    // ── UI-only state ──
    Q_PROPERTY(bool debugWarningActive READ debugWarningActive WRITE setDebugWarningActive NOTIFY debugWarningActiveChanged)
    Q_PROPERTY(bool debugCriticalActive READ debugCriticalActive WRITE setDebugCriticalActive NOTIFY debugCriticalActiveChanged)

    // ── Which source is feeding this object ──
    Q_PROPERTY(bool simulated READ simulated NOTIFY simulatedChanged)

public:
    explicit VehicleData(QObject *parent = nullptr);

    qreal vehicleSpeed() const { return m_vehicleSpeed; }
    qreal motorRpm() const { return m_motorRpm; }
    qreal busVoltage() const { return m_busVoltage; }
    qreal busCurrent() const { return m_busCurrent; }
    qreal netPower() const { return m_netPower; }
    qreal netPowerAveraged() const { return m_netPowerAveraged; }
    qreal efficiency() const { return m_efficiency; }
    qreal motorTemp() const { return m_motorTemp; }
    qreal heatsinkTemp() const { return m_heatsinkTemp; }
    qreal dspBoardTemp() const { return m_dspBoardTemp; }
    qreal odometer() const { return m_odometer; }
    qreal dcBusAmpHours() const { return m_dcBusAmpHours; }
    int errorFlags() const { return m_errorFlags; }
    int limitFlags() const { return m_limitFlags; }
    bool canHealthy() const { return m_canHealthy; }
    bool vehicleStopped() const { return m_vehicleStopped; }

    qreal netCurrent() const { return m_netCurrent; }
    bool netCurrentValid() const { return m_bmsValid; }
    qreal packTemp() const { return m_packTemp; }
    qreal packTempMin() const { return m_packTempMin; }
    qreal cellVoltageMax() const { return m_cellVoltageMax; }
    qreal cellVoltageMin() const { return m_cellVoltageMin; }
    qreal packDeltaV() const { return m_packDeltaV; }
    int essFlags() const { return m_essFlags; }
    bool essLimitsConfigured() const;
    bool bmsFault() const { return m_bmsFault; }
    bool bmsValid() const { return m_bmsValid; }
    qreal stateOfCharge() const { return m_stateOfCharge; }
    bool motorValid() const { return m_motorValid; }
    DeviceStatus motorStatus() const { return m_motorStatus; }
    DeviceStatus vcuStatus() const { return m_vcuStatus; }
    DeviceStatus gpsStatus() const { return m_gpsStatus; }
    DeviceStatus telemetryStatus() const { return m_telemetryStatus; }
    DeviceStatus bmsStatus() const { return m_bmsStatus; }
    int vcuState() const { return m_vcuState; }
    int vcuErrorCode() const { return m_vcuErrorCode; }
    int vcuWarningCode() const { return m_vcuWarningCode; }
    int vcuRefusedRequest() const { return m_vcuRefusedRequest; }
    int vcuRefusalReason() const { return m_vcuRefusalReason; }

    bool leftBlinker() const { return m_leftBlinker; }
    bool rightBlinker() const { return m_rightBlinker; }
    bool hazardActive() const { return m_hazardActive; }
    QString driveMode() const { return m_driveMode; }
    qreal pedalPercent() const { return m_pedalPercent; }
    bool pedalValid() const { return m_pedalValid; }
    bool onePedalActive() const { return m_onePedalActive; }
    qreal pedalRegenEnd() const { return m_pedalRegenEnd; }
    qreal pedalCoastEnd() const { return m_pedalCoastEnd; }
    bool debugWarningActive() const { return m_debugWarningActive; }
    bool debugCriticalActive() const { return m_debugCriticalActive; }
    bool simulated() const { return m_simulated; }

    void setLeftBlinker(bool v);
    void setRightBlinker(bool v);
    void setHazardActive(bool v);
    void setDriveMode(const QString &v);
    void setDebugWarningActive(bool v);
    void setDebugCriticalActive(bool v);

    // ── Ingest ──
    //
    // The reader routes on sender. Every call pets the bus watchdog
    // (canHealthy); each also refreshes its own device's liveness.

    // One frame from the motor controller's range (0x400-0x41F), decoded or
    // not -- a short or unconsumed frame still proves the controller is alive.
    // Only call this for that range.
    void applyDecodedFrame(const ws22::DecodedFrame &frame);

    // Applies one decoded BMS frame, pets the bus watchdog and refreshes the
    // separate BMS staleness timer.
    void applyDecodedBmsFrame(const bms::DecodedFrame &frame);

    // One frame from the VCU block (0x600-0x607). Only the VCU's own frames
    // (frame.fromVcu) refresh the VCU's liveness.
    void applyDecodedVcuFrame(const vcu::DecodedFrame &frame);

    // A GPS frame from the logger (0x708-0x70F). Liveness only.
    void noteGpsFrame();

    // Any other frame the filter lets through: proves the bus is alive, and
    // nothing more.
    void noteBusFrame();

    // Marks this instance as simulator-fed. Enables the BMS placeholder values
    // so UI work is not blocked, and disables the CAN watchdog.
    void setSimulated(bool v);

    // Used only by VehicleSimulator.
    void setSimulatedMotorState(qreal speedKmh, qreal rpm, qreal voltage, qreal current);
    void setSimulatedTemps(qreal motor, qreal heatsink, qreal dsp, qreal pack);
    void setSimulatedEnergy(qreal odometerKm, qreal ampHours);
    void setSimulatedFlags(int errorFlags, int limitFlags);
    void setSimulatedBms(qreal netCurrent, qreal packDeltaV, bool fault);
    void setSimulatedCells(qreal cellVoltageMin, qreal cellVoltageMax,
                           qreal cellTempMin, qreal cellTempMax);
    void setSimulatedPedal(qreal percent);

signals:
    void vehicleSpeedChanged();
    void motorRpmChanged();
    void busVoltageChanged();
    void busCurrentChanged();
    void netPowerChanged();
    void netPowerAveragedChanged();
    void efficiencyChanged();
    void motorTempChanged();
    void heatsinkTempChanged();
    void dspBoardTempChanged();
    void odometerChanged();
    void dcBusAmpHoursChanged();
    void errorFlagsChanged();
    void limitFlagsChanged();
    void canHealthyChanged();
    void vehicleStoppedChanged();
    void netCurrentChanged();
    void packTempChanged();
    void packTempMinChanged();
    void cellVoltageMaxChanged();
    void cellVoltageMinChanged();
    void packDeltaVChanged();
    void essFlagsChanged();
    void bmsFaultChanged();
    void bmsValidChanged();
    void stateOfChargeChanged();
    void motorValidChanged();
    void motorStatusChanged();
    void vcuStatusChanged();
    void gpsStatusChanged();
    void telemetryStatusChanged();
    void bmsStatusChanged();
    void vcuStateChanged();
    void vcuErrorCodeChanged();
    void vcuWarningCodeChanged();
    void vcuRefusalChanged();
    void leftBlinkerChanged();
    void rightBlinkerChanged();
    void hazardActiveChanged();
    void driveModeChanged();
    void pedalPercentChanged();
    void pedalValidChanged();
    void onePedalActiveChanged();
    void pedalZonesChanged();
    void debugWarningActiveChanged();
    void debugCriticalActiveChanged();
    void simulatedChanged();

private:
    void recomputeDerived();
    void recomputePedalZones();
    void recomputeEssFlags();
    void publishAveragedPower();
    void petBmsWatchdog();
    void onBmsWatchdogTimeout();
    void setBmsValid(bool v);
    void clearBmsReadings();
    void petWatchdog();
    void onWatchdogTimeout();
    void setCanHealthy(bool v);
    void petMotorWatchdog();
    void onMotorWatchdogTimeout();
    void setMotorValid(bool v);
    void petVcuWatchdog();
    void onVcuWatchdogTimeout();
    void recomputeVcuStatus();
    void onGpsWatchdogTimeout();
    void setDeviceStatus(DeviceStatus &field, DeviceStatus v, void (VehicleData::*changed)());
    void applyDriveMode(const QString &v);
    void applyPedalPercent(qreal percent);
    void setPedalValid(bool v);
    void setOnePedalActive(bool v);
    void setVcuState(int v);
    void setVcuCodes(int errorCode, int warningCode);
    void setVcuRefusal(int request, int reason);

    static constexpr qreal kUnknown = std::numeric_limits<qreal>::quiet_NaN();

    qreal m_vehicleSpeed = kUnknown;
    qreal m_motorRpm = kUnknown;
    qreal m_busVoltage = kUnknown;
    qreal m_busCurrent = kUnknown;
    qreal m_netPower = kUnknown;
    qreal m_netPowerAveraged = kUnknown;
    qreal m_powerSum = 0.0;      // accumulator for the 10 s mean
    int   m_powerSamples = 0;
    qreal m_efficiency = kUnknown;
    qreal m_motorTemp = kUnknown;
    qreal m_heatsinkTemp = kUnknown;
    qreal m_dspBoardTemp = kUnknown;
    qreal m_odometer = kUnknown;
    qreal m_dcBusAmpHours = kUnknown;
    int m_errorFlags = 0;
    int m_limitFlags = 0;
    bool m_canHealthy = false;
    // Starts true: a dashboard that has heard no speed yet is not moving.
    bool m_vehicleStopped = true;

    // Unknown until the BMS frame carrying each one arrives, not 0.0. bmsValid
    // goes true on any BMS frame, and 0x100-0x102 arrive about a second apart,
    // so a 0.0 here showed as a green "0°C" PACK -- and, once the ESS limits
    // are set, would compare as a 0 V cell and raise a false under-voltage
    // critical at every start. NaN compares false against every limit.
    qreal m_netCurrent = kUnknown;
    qreal m_packTemp = kUnknown;
    qreal m_packTempMin = kUnknown;
    qreal m_cellVoltageMax = kUnknown;
    qreal m_cellVoltageMin = kUnknown;
    qreal m_packDeltaV = kUnknown;
    int m_essFlags = 0;
    qreal m_stateOfCharge = kUnknown;
    bool m_bmsFault = false;
    bool m_bmsValid = false;

    bool m_motorValid = false;
    bool m_motorEverHeard = false;
    DeviceStatus m_motorStatus = DeviceStatus::Unknown;

    // Unknown until their first frame. Telemetry has no source and stays grey.
    DeviceStatus m_vcuStatus = DeviceStatus::Unknown;
    DeviceStatus m_gpsStatus = DeviceStatus::Unknown;
    DeviceStatus m_telemetryStatus = DeviceStatus::Unknown;
    DeviceStatus m_bmsStatus = DeviceStatus::Unknown;
    bool m_vcuAlive = false;
    bool m_vcuEverHeard = false;
    bool m_gpsEverHeard = false;
    int m_vcuState = -1;
    int m_vcuErrorCode = 0;
    int m_vcuWarningCode = 0;
    int m_vcuRefusedRequest = 0;
    int m_vcuRefusalReason = 0;

    bool m_leftBlinker = false;
    bool m_rightBlinker = false;
    bool m_hazardActive = false;
    // Empty means "no gear reported". Every QML comparison against D/N/R then
    // fails, so no letter is highlighted.
    QString m_driveMode;
    qreal m_pedalPercent = 0.0;
    bool m_pedalValid = false;
    bool m_onePedalActive = false;
    qreal m_pedalRegenEnd = kUnknown;
    qreal m_pedalCoastEnd = kUnknown;
    bool m_debugWarningActive = false;
    bool m_debugCriticalActive = false;
    bool m_simulated = false;

    QTimer m_watchdog;
    // One per device, because "the bus is alive" says nothing about any one
    // device on it, and each broadcasts at its own rate.
    QTimer m_motorWatchdog;
    QTimer m_vcuWatchdog;
    QTimer m_vcuRefusalHold;
    QTimer m_gpsWatchdog;
    // Separate from m_watchdog: BMS frames are an order of magnitude slower
    // than the motor controller's, so they need their own staleness window.
    QTimer m_bmsWatchdog;
    QTimer m_powerAverageTimer;
};
