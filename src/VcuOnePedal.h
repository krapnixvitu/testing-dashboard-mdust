#pragma once

#include <cmath>

// The VCU's one-pedal curve: where on the accelerator regen ends and drive
// starts, at a given motor speed.
//
// A COPY, not a source. The VCU implements this behaviour; the dashboard only
// draws it on the pedal bar. The truth is the vehicle-control-unit repo:
// lib/controller/vehicle_config.hpp (the numbers) and lib/controller/
// one_pedal.hpp (the shape), applied in drive_map.cpp to the motor
// controller's |rpm|. Mirrored from commit f9dc084 on 3 Dec 2026. Change these
// only together with that repo -- if the two drift apart, the bar shows the
// driver a regen zone the car does not have.
//
// At full speed regen covers the bottom 25 % of the travel and a 10 % coast
// band sits above it. Below 10 km/h the regen zone shrinks (gone at 5 km/h)
// and below 5 km/h the coast band does (gone at 3 km/h), so a stopped car
// pulls away on the first millimetre of pedal.
//
// Pure C++, no Qt, so it is testable on Windows like the decoders.
namespace vcu::onepedal {

constexpr double kPi = 3.14159265358979323846;
// The VCU's own wheel radius. Deliberately not the motor controller's
// vehicle-velocity figure: the VCU converts rpm itself, and it is the VCU's
// answer the bar has to match.
constexpr double kWheelRadiusM = 0.274;

constexpr double kRegenEndPedal = 0.25;     // regen below this, at full speed
constexpr double kCoastBandWidth = 0.10;    // zero torque above regen, at full speed
constexpr double kRegenZeroSpeedKmh = 5.0;  // regen zone 0 wide up to here ...
constexpr double kRegenFullSpeedKmh = 10.0; // ... and full width from here
constexpr double kCoastZeroSpeedKmh = 3.0;  // coast band 0 wide up to here ...
constexpr double kCoastFullSpeedKmh = 5.0;  // ... and full width from here

constexpr double rpmToKmh(double rpm)
{
    return rpm * 2.0 * kPi * kWheelRadiusM * 60.0 / 1000.0;
}

// 0 at or below `zero`, 1 at or above `full`, linear between. NaN in, NaN out.
constexpr double ramp(double value, double zero, double full)
{
    return value <= zero ? 0.0 : (value >= full ? 1.0 : (value - zero) / (full - zero));
}

// Zone boundaries as fractions of the pedal travel, 0..1. Below regenEnd the
// car regenerates, above coastEnd it drives, between them it coasts.
struct Zones {
    double regenEnd;
    double coastEnd;
};

// NaN rpm (motor controller not heard) gives NaN boundaries: an unknown speed
// is an unknown curve, not the full-speed one.
inline Zones zonesAtRpm(double motorRpm)
{
    const double kmh = rpmToKmh(std::fabs(motorRpm));
    const double regenEnd = kRegenEndPedal * ramp(kmh, kRegenZeroSpeedKmh, kRegenFullSpeedKmh);
    const double coastEnd = regenEnd + kCoastBandWidth * ramp(kmh, kCoastZeroSpeedKmh, kCoastFullSpeedKmh);
    return Zones{regenEnd, coastEnd};
}

} // namespace vcu::onepedal
