# Implementation Guide (Detailed)

This document describes how the current dashboard implementation works.
Audience: developers. It focuses on architecture, data flow and extension
points, not UI layout (see `docs/ui-layout.md`) and not CAN concepts (see
`docs/concepts.md`).

## 1) Overview
- Architecture: QML UI driven by a **C++ backend**, `VehicleData`.
- That backend is fed by **one of two sources**, chosen at runtime:
  - `SocketCanReader` — real CAN frames. Linux only.
  - `VehicleSimulator` — a synthetic drive cycle. All platforms.
- Target runtime: Raspberry Pi 4. Development on Windows, which has no
  SocketCAN and therefore always uses the simulator.
- Build system: CMake + Qt 6 QML module.

### Design rule: QML cannot tell which source is live

QML only ever sees `VehicleData`. Nothing in the UI branches on platform or on
whether data is real. This is why the simulator is plain cross-platform C++
rather than a Windows-only mock: both platforms exercise the same backend code
path, so Windows testing is meaningful.

Only `SocketCanReader` is wrapped in `#ifdef Q_OS_LINUX`.

### Design rule: absent data is never a plausible number

Values with no hardware behind them read as unknown, not as zero. BMS readouts
show `--` with a grey dot, and an unreported gear dims all three of D/N/R. A
zero that looks like a measurement is worse than an obvious blank.

Motor-controller readings are **NaN until the controller is first heard**, and the
decoder passes a NaN the controller sends straight through rather than replacing it.
QML treats anything non-finite as unknown, and the race screen also blanks every
motor-controller value while `motorValid` is false (see Watchdogs below), so a
controller that has gone quiet shows `--` rather than its last numbers.

## 2) Build + Run

### Configure
```
cmake -B build -G "MinGW Makefiles"
```

On the current Windows dev machine Qt 6.10.1 is at `Z:/Qt/6.10.1/mingw_64` and is
already on `PATH`, so CMake finds it unaided. On a machine where it is not, point at it
explicitly:

```
cmake -B build -DCMAKE_PREFIX_PATH="<qt-install>/mingw_64"
```

On the Pi, Qt comes from `apt` and CMake finds it without `CMAKE_PREFIX_PATH`.

### Build
```
cmake --build build
```

### Run
```
./build/SolarDashboard.exe
```

### Command-line flags

| Flag | Effect |
| :--- | :--- |
| `--can-interface <name>` | CAN interface to open. Default `can0`. |
| `--simulate` | Force the simulator even where SocketCAN exists. |
| `--kiosk` | Borderless fullscreen for the in-car display, mouse cursor hidden. `Esc` quits, wired only in this mode. Independent of the other flags. |
| `--panel <5in\|7in>` | Size the window to 800x480 or 1024x600 and lock it there. `--kiosk` overrides it, since fullscreen takes the panel's own size. |

With no flags on Linux the app listens on `can0` (`Listening on can0.`). If the interface
cannot be opened it does **not** fall back to the simulator: it logs
`Could not open can0 (...). Showing no data and retrying every 2 s.`, shows a dead bus
(red CAN dot, every reading `--`) and keeps retrying, logging again only when the reason
changes (D30). The socket is non-blocking, which the read loop depends on: it drains
until `read()` reports the queue empty. On Windows it prints
`SocketCAN unavailable on this platform; using simulator.` and continues.

### Tests
```
cmake -B build -DBUILD_TESTING=ON
ctest --test-dir build
```

Four suites, all runnable on Windows:
- `test_decoder` — frame decoding for every supported message, plus malformed
  input, short frames, and NaN/infinity passed through unchanged.
- `test_vehicledata` — gear and hazard source ownership, BMS validity gating, the
  per-device watchdogs (a drive command alone must not keep the motor dot alive),
  readings unknown until heard, gear and pedal from VCU frames, derived power with NaN
  kept out of the averages, and that no ESS alert fires while the limits are unset.
- `test_bms_decoder` — big-endian byte placement for every BMS frame, signed current
  and sub-zero temperatures, short frames, and identifiers that must not decode.
- `test_vcu_decoder` — every VCU frame the dashboard reads, checked against the golden
  bytes in the VCU repo's own tests, plus short frames and the sender split (which IDs
  the VCU transmits, which it only receives).

The decoders deliberately have no Qt and no socket dependencies, which is what
makes decoding testable without hardware or a CAN bus.

## 3) Runtime Architecture

### C++ Entry Point
File: `main.cpp`
- Creates `QGuiApplication` and `QQmlApplicationEngine`.
- Parses the command-line flags above.
- Constructs `VehicleData`, then picks a source: `SocketCanReader` on Linux if
  the interface opens, otherwise `VehicleSimulator`.
- Exposes the backend to QML as the **context property `backend`**.
- Loads `qrc:/SolarDashboard/qml/Main.qml`.

### Backend sources (`src/`)

| File | Responsibility |
| :--- | :--- |
| `VehicleData.h/.cpp` | The `QObject` QML binds to. Holds all telemetry as `Q_PROPERTY`, computes derived values, runs the bus and per-device watchdogs. |
| `WaveSculptorDecoder.h/.cpp` | Pure function: CAN ID + payload + DLC → `DecodedFrame`. No Qt, no sockets. |
| `BmsDecoder.h/.cpp` | The same for the Lithium Balance BMS. Extended 29-bit IDs, big-endian payloads. |
| `VcuDecoder.h/.cpp` | The same for the VCU: `VCUPedalState` `0x600` (DLC 7), `VCUError` `0x603` (DLC 8), `VCUState` `0x604` (DLC 6). Little endian. Also says which IDs in `0x600`–`0x607` the VCU itself transmits. |
| `BmsLimits.h` | ESS thresholds and alert bits, all unset until the BMS Operational Limits are exported. |
| `SocketCanReader.h/.cpp` | Opens a raw CAN socket, installs a kernel filter, reads frames via `QSocketNotifier`. Linux only. |
| `VehicleSimulator.h/.cpp` | Timer-driven synthetic drive cycle. Replaced the old `MockBackend.qml`. |

### QML Module
File: `CMakeLists.txt`
- `qt_add_qml_module(...)` registers the QML files as a module.
- All QML is embedded into the executable as resources (`qrc:/`).

## 4) Data Flow

```
  CAN bus                                    (development only)
     |                                              |
  SocketCanReader  --\                              |
  (Linux, filtered)   \                             |
    routes on          >--  VehicleData  <-----  VehicleSimulator
    CAN_EFF_FLAG      /           |
                     /            |  context property `backend`
  WaveSculptorDecoder  (standard, little endian)
  BmsDecoder           (extended, big endian)
  VcuDecoder           (standard, little endian, short frames)
                                v
                          qml/Main.qml
                                |  Loader
                                v
              RaceDashboard.qml  or  DebugDashboard.qml
                                |
              SpeedGauge / InfoBar / TempBar / overlays
```

### Ingest path (real CAN)
1. `SocketCanReader` is woken by `QSocketNotifier` when a frame arrives.
2. The kernel has already dropped anything outside the accepted ID ranges **and frame
   formats** — standard `0x400`-`0x41F` / `0x500`-`0x51F` (motor controller and the
   commands sent to it), `0x600`-`0x607` (VCU), `0x708`-`0x70F` (GPS), and extended
   `0x100`-`0x107` (BMS). Error and remote frames are skipped. **Short frames are
   kept**: `VCUPedalState` is 7 bytes and `VCUState` 6, and each decoder refuses a frame
   shorter than its own message instead.
3. The reader branches on `CAN_EFF_FLAG`: extended frames go to `bms::decode()`.
   Standard frames are routed by range: the motor controller's to `ws22::decode()`, the
   VCU block to `vcu::decode()`, GPS to `noteGpsFrame()`, and anything else (the
   `0x501` drive command, for instance) to `noteBusFrame()`. Routing on the flag first
   matters because the decoders read bytes in different directions, so a misrouted
   frame decodes to plausible nonsense instead of failing.
4. `VehicleData::applyDecodedFrame()`, `applyDecodedBmsFrame()` or
   `applyDecodedVcuFrame()` stores the values, recomputes derived figures, emits change
   signals, and pets the bus watchdog plus that device's own.
5. QML bindings update automatically.

### Watchdogs

Liveness is per device. "Some frame arrived" says nothing about the motor controller:
the VCU sends it a drive command (`0x501`) every 10 ms whether it is alive or not.

| Property | Window | Petted by | On expiry |
| :--- | :--- | :--- | :--- |
| `canHealthy` (CAN dot) | 500 ms | any accepted frame | false |
| `motorValid`, `motorStatus` | 1 s | frames from `0x400`-`0x41F` only | `motorValid` false, status Fault; the race screen blanks the motor-controller values |
| `vcuStatus` | 1 s | frames the VCU itself sends (`0x600`, `0x603`-`0x605`) | Fault; gear, pedal and one-pedal state cleared to unknown |
| `gpsStatus` | 3 s | `0x708`-`0x70F` | Fault |
| `bmsValid`, `bmsStatus` | 3 s | BMS frames, decoded or not | `bmsValid` false, status Fault, readings cleared to NaN |

A device never heard reports `Unknown` (grey); one heard and then lost reports `Fault`
(red). The BMS window is longer because it broadcasts every 900-1100 ms, GPS's because
its rate is not yet known. The BMS readings start as NaN and each one becomes known only
with the frame that carries it, since any BMS frame proves the BMS alive but the three
decoded ones arrive about a second apart (D32). In simulator mode the motor, VCU and GPS watchdogs are
stopped and the simulator stands in for the motor controller and the VCU; GPS and
telemetry stay `Unknown`.

### Derived values
Computed in `VehicleData::recomputeDerived()`, not in QML, so there is one
authoritative definition:
- `netPower` = bus voltage × bus current, instantaneous
- `netPowerAveraged` = a rolling mean of `netPower`, republished every **10 s** by
  `publishAveragedPower()`. This is what the driver reads: instantaneous power is too
  twitchy to act on. An average rather than a snapshot, so a transient spike cannot be
  frozen on screen for a whole window. `netPower` itself stays instantaneous, because
  efficiency and telemetry both want the real thing.
- `efficiency` = a smoothed bus-side Wh per km, updated only above 5 km/h

A NaN input (motor controller not yet heard, or a NaN it sent) is kept out of the
power average and the efficiency smoothing; a 10 s window with no finite sample
publishes NaN, which the screen shows as `--`.

### Device status
`VehicleData::DeviceStatus` is a four-state enum — `Unknown`, `Healthy`, `Warning`,
`Fault` — backing the footer dots for MOTOR, VCU, GPS and telemetry. An enum rather
than a bool so an amber state can be added without reshaping the data model.

- `motorStatus` — liveness only (see Watchdogs).
- `vcuStatus` — liveness, plus Fault on a non-zero `VCUError` error code or the VCU
  reporting its FAULT state, and **Warning (amber) while the VCU is holding the car**:
  any of `vcu::kWarningsForStatus` (waiting for Neutral, pedal release, standstill, the
  motor controller, or a pedal signal). The other warnings are stored in
  `vcuWarningCode` but do not change the dot.
- `vcuRefusedRequest` / `vcuRefusalReason` — the latest refused driver request, held
  `kRefusalHoldMs` (2 s) past the last frame carrying it. On VCU silence the error,
  warning and refusal codes all clear to 0, so no alert outlives its source.
- `bmsStatus` — liveness only; `bmsFault`, when it has a source, also reds the dot in QML.
- `gpsStatus` — liveness only; nothing is decoded from the GPS frames.
- `telemetryStatus` — no source; always `Unknown`.

`canHealthy` and `bmsValid`/`bmsFault` predate the enum and are left alone; `bmsValid`
still gates the BMS readings, `bmsStatus` drives the dot.

### Resolution independence

Every size in the Race Mode tree is written against an **800x480 reference design** and
multiplied by `RaceDashboard._uiScale`:

```qml
readonly property real _uiScale: Math.min(width / 800, height / 480)
function px(n) { return Math.round(n * uiScale) }
```

1.0 on the 5in panel, 1.25 on the 7in. Each child component declares
`property real uiScale` and its own `px()`, and RaceDashboard threads the value down the
same way it threads the theme colours. **A new size must be written `px(n)`**; a bare
pixel value silently stops scaling.

The side cards divide their height into equal blocks (`col._blockH`) rather than stacking
fixed heights. That is deliberate: the Pi has no Segoe UI and substitutes a font with
different metrics, so a layout that exactly fits on Windows could overflow there. Blocks
sized as a share of the card cannot overflow — the content just centres in whatever it is
given.

### ESS warnings
Thresholds live in `src/BmsLimits.h`, **all unset (NaN)** until the BMS
Operational Limits export (`docs/reference/LithiumBalance_BMS_CAN_Reference.md` §5a). They will also need splitting into charge and discharge limits to match BWSC
Reg. 2.5.5/2.5.6 — see `docs/regulatory-compliance.md` §2. Every comparison against NaN is false, so no ESS alert can fire — an
unconfigured dashboard raises nothing rather than something wrong, and
`essLimitsConfigured` exposes that state instead of letting it look safe.

`VehicleData::recomputeEssFlags()` builds the `essFlags` bitfield (values in
`bms::EssFlag`), which `RaceDashboard.qml` masks the same way it masks `errorFlags`.
Over-voltage and over-temperature escalate warning to critical; under-voltage and
over-current warn first because the driver can recover them by lifting off;
under-temperature is warning-only.

### Gear ownership
Gear comes from the VCU's `VCUState` (`0x604`): direction 1 / 0 / −1 is D / N / R,
anything else is unknown and dims all three letters. The same frame's drive mode sets
`onePedalActive` (mode 3, `CUSTOM_CONTROL`), which the pedal bar needs. Pedal travel
comes from `VCUPedalState` (`0x600`); `pedalValid` follows its `ACCELERATOR_OK` flag,
because the VCU reports 0 for a faulty accelerator. Layouts are the canbus repo's
`json/messages.json`; meaning and timing are `docs/vcu-can-spec.md` in the VCU repo.

`setDriveMode()` — the QML-writable path — **rejects writes unless the backend is in
simulator mode.** Gear is selected elsewhere in the car and announced over CAN; the
dashboard only displays it. Keyboard gear input is development-only fake data, so it is
accepted from the simulator and ignored on a live bus. The rule lives in C++
rather than QML so there is a single place it can be enforced.

### Hazard ownership

`setHazardActive()` applies the same rule for the same reason: the hazard tell-tale
is a regulatory verification that the car's indicators really are flashing, so a
keypress must not be able to assert it on a live bus. `H` is development-only input.
While hazard is engaged the simulator drives **both** blinkers in sync, overriding
the turn-signal cycle.

No blinker or hazard message is decoded yet, so on a live bus neither ever lights.

## 5) Component Responsibilities

### `qml/Main.qml`
- Root window (800x480); background is a flat `#000000`
- Owns `dashboardMode` ("race"/"debug")
- Mode controller: loads `RaceDashboard.qml` or `DebugDashboard.qml` via Loader,
  injecting `backend`
- Handles all development key input: `D`, `M`, `W`, `C`, `H`, arrow keys
- Displays a brief mode indicator on switch

### `qml/RaceDashboard.qml`
- Race-focused dashboard variant (default mode), and **the only maintained one**
- Receives `backend` from Main.qml
- Owns the palette as `readonly property color` constants and passes those colours
  down to every child component
- Layout: three rounded cards (InfoBar / SpeedGauge / TempBar) over a 32 px
  footer. **No top bar** — blinkers and the hazard triangle are overlaid on the
  centre card
- Computes alert states and drives the alert background, AlertBanner and CriticalOverlay

### `qml/DebugDashboard.qml`
- Debug/diagnostic variant. Frozen copy of an older design
- Layout: 36 px top bar (glyph blinkers + title), flat sidebars separated by
  lines, footer with CAN dot / pipe-separated limits / bus current
- Duplicates the alert logic from RaceDashboard rather than sharing it

> **Broken — see §9.** It passes no colours to its children, so they fall back to a
> default near-black text colour against a near-black background.

### `qml/SpeedGauge.qml`
- Large animated speed number + "km/h" and the D/N/R gear triplet
- Swaps the speed for the team logo via a QML state machine while in **Neutral and
  below 5 km/h**, hiding it again above 6 km/h. The 1 km/h gap is hysteresis: a single
  threshold would let a jittering speed reading flicker the logo against the speed
  number.
- `speedValid` (bound to `backend.motorValid`) shows `--` instead of the speed. It
  defaults to `true` so `DebugDashboard`, which does not set it, is unchanged.
- Contains the retired speed arc, tick marks and RPM readout, all
  `visible: false`

### `qml/InfoBar.qml`
- Three blocks: battery charge bar with the percentage inside it over bus voltage,
  net power, efficiency
- The percentage is derived from bus voltage, **not** the BMS state of charge, whose
  output is faulty and under investigation. `backend.stateOfCharge` is decoded and
  waiting for one binding change
- Power binds to `netPowerAveraged`, the 10 s mean, not the instantaneous value
- Pack current is still passed in but no longer displayed
- `valid` (bound to `backend.motorValid`) blanks battery, voltage, power and efficiency
  to `--` and hides the battery fill; a non-finite value does the same per readout.
  Defaults to `true` for `DebugDashboard`

### `qml/TempBar.qml`
- MOTOR and PACK temperature rows only, in the **top half** of the card
- Keeps `_blockH` at a quarter of the card rather than dividing by the row count, so the
  rows stay their original size and the bottom half is held open for a planned addition
- Gates the PACK row behind `bmsValid` and the MOTOR row behind `motorValid`, each with a
  finite reading

### `qml/TempReadout.qml`
- Reusable single temperature row: label, status dot, value
- `valid: false` renders `--` with a grey dot

### `qml/HazardIndicator.qml`
- Red hazard triangle, shown centred between the two blinker arrows
- Single SVG; the colour is baked in
- Steady while active; the flashing verification comes from both arrows at once

### `qml/PedalBar.qml`
- Vertical one-pedal-drive pedal position bar, in the centre card right of the speed
- Three zone bands (regen, coast, drive) that **move with speed**, bound to
  `backend.pedalRegenEnd` / `pedalCoastEnd`: 25 / 35 % from 10 km/h up, shrinking to
  nothing at a standstill, as the VCU's one-pedal curve does (D29). The boundaries glide
  over 200 ms, the speed frame interval. NaN boundaries (motor controller silent) draw the
  whole track in the no-data grey, with only the marker
- The bands are square rectangles; the track's rounded corners come from `cornerMask`, a
  ring in the card colour (`backgroundColor`) laid over the corners and cut to the track
  by the clipper. Any band can be the bottom one and a sliver cannot carry the radius.
  Not `MultiEffect` / `OpacityMask`: those need modules the Pi's Qt may not have
- A white marker travels the full height
- `active` gates the whole component: Drive, the VCU in one-pedal mode
  (`onePedalActive`), and its accelerator reported healthy (`pedalValid`)
- The marker centre travels `[thickness/2, height - thickness/2]` rather than the raw
  0-100 range, so it sits flush at both ends instead of hanging half outside the track
- The reveal is a **wipe**, not a squash: a clipping `Item` grows from the bottom while
  the bands keep their true heights, so the reveal never looks like the zones changing
- The marker is a plain white `Rectangle`, no edging. It previously carried a dark line
  top and bottom, which existed because white on the old amber drive band was the weakest
  pairing; teal made every band dark enough that white carries on its own. If it ever
  needs bringing back, the working construction was the marker rectangle itself showing
  through above and below an inset white core -- **not** `border` (always all four sides,
  and capping the ends reads as inset rather than spanning), and **not** two separate line
  items, which visibly drifted against the core as it moved
- The marker's `y` and thickness are snapped to **device** pixels via
  `Screen.devicePixelRatio`, not logical ones. Logical rounding is not enough: at 1.5x
  a logical integer sits on a half device pixel, so the marker resolves onto different
  physical rows from frame to frame. With the edging present, logical rounding made the
  edges swap between 1 and 2 device px (always summing to 3) while device snapping held a
  constant 2 / 5 / 2; borderless, it keeps the white run at a constant 9 device px instead
  of shimmering. Still required. Same reasoning as the SVG rasterisation
  in `HazardIndicator.qml`
- The curve is computed in C++, not here: `src/VcuOnePedal.h` is a copy of the VCU's
  `one_pedal.hpp` and `vehicle_config.hpp`, applied to the motor controller's |rpm| with
  the VCU's own wheel radius (0.274 m), in `VehicleData::recomputePedalZones()`. Change it
  only together with the VCU repo

### `qml/ArrowIndicator.qml`
- Blinker arrow. Colour is baked into the SVG, so its `activeColor` property is
  unused. It used to pick between day and night variants; those were deleted with
  day mode

> **Every `Image` pointed at a large asset sets `sourceSize`.** The team logo source is
> 1024x1024; without it Qt decodes the whole thing into a ~4 MB texture to paint a 150 px
> square. `SpeedGauge`, `TempBar` and `HazardIndicator` all set it to the drawn size times
> `Screen.devicePixelRatio`. Worth keeping consistent on a 2 GB Pi.

> **Both team logos are driven by one predicate.** `RaceDashboard._neutralLogoVisible`
> (`driveMode === "N" && backend.vehicleStopped`) is passed to `SpeedGauge.logoVisible`
> and inverted into `TempBar.showLogo`, so only one logo is ever up and the centre one
> wins. `SpeedGauge` used to compute this itself with a hand-rolled 5/6 km/h hysteresis;
> that predicate now lives in C++ as `vehicleStopped`, added for the alert takeover gate,
> so the duplicate is gone.
>
> The centre swap is a single parallel `Transition` at 560 ms, matching the pedal bar
> reveal and `TempBar`'s logo fade. It was two sequential transitions at 150 ms each.

### `qml/CriticalOverlay.qml`
- Full-screen flashing overlay, **gated on `backend.vehicleStopped`**. It hides speed,
  gear and both indicators, so it is not allowed to appear while the car is moving
- While moving, a critical is carried by the alert background and `AlertBanner` instead

### `qml/AlertBanner.qml`
- Replaces the old `WarningBanner.qml`, which was a top strip that completely covered the
  blinker arrows and hazard triangle
- Bottom-anchored, slides up over the footer, carries **both** severities via `severity`
- Anchors itself rather than letting the caller do it: the slide direction and the edge it
  slides from are one decision, and splitting them across two files is how the old version
  ended up hard to move
- Two lines (action, then cause) plus a `+N` badge for additional live faults

> **Alert presentation is latched while it exits.** `RaceDashboard` renders from
> `_shownSeverity` / `_shownAction` / `_shownCause` / `_shownColor`, not the live derived
> values, held by `Binding { restoreMode: Binding.RestoreNone }` gated on `_alertActive`.
> Without this the banner re-derives the moment an alert clears — severity falls back to
> "warning" and the strings empty — so a departing critical repainted itself as a blank
> amber banner for the whole 300 ms slide-out. `RestoreNone` matters: the default
> `RestoreBindingOrValue` puts the previous value back and undoes the latch.
>
> The alert background is keyed off `opacity > 0` rather than `_alertActive` for the same
> reason: binding `visible` to the live flag hid it instantly and its fade never ran.
>
> **The banner's slide is also gated on `_armed`**, set the first time it is genuinely
> shown. `uiScale` derives from the root item size, which is 0 until the Loader lays it
> out, so the banner's `height` starts at 0 — and its resting position, `-height`, is then
> 0, the *visible* position. When the real size arrived, `height` jumped 0 → 80 and the
> `Behavior` animated the margin 0 → −80, playing the exit animation for a banner that had
> never appeared. It showed as a blank amber flash about 250 ms after launch. Any
> `Behavior` on a property derived from `px()` has this hazard.

### `qml/WarningTriangle.qml`
- The warning triangle, drawn on a `Canvas` rather than typed as U+26A0
- U+26A0 renders as a **colour emoji** on Windows (Segoe UI Emoji), which ignores the
  `color` property and leaves an amber triangle on the red critical ground. U+FE0E, the
  text-presentation variation selector, does not override it
- Drawing needs no font, no import and no asset, and renders identically on the dev
  machine and the Pi, whose font sets differ

## 6) Alert Logic

Motor and bus conditions are derived in QML from `backend.errorFlags` and
`backend.limitFlags` by masking individual bits, per the WaveSculptor status
message. **ESS conditions are different**: they are computed in C++ by
`VehicleData::recomputeEssFlags()` and exposed as the `essFlags` bitfield, which
QML masks the same way. That keeps the thresholds in one place rather than
copied into each dashboard.

- **Critical overlay** — hardware/software over-current, DC bus over-voltage,
  IGBT desaturation, motor or heat sink above 80 °C, a VCU fault, a BMS fault, or an ESS
  critical (cell over/under voltage, cell over-temperature, over-current).
- **Warning banner** — motor or heat sink 70–80 °C, bus voltage lower
  limit, motor over-speed, 15 V rail under-voltage, bad hall sequence, or an ESS
  warning (the same four, plus cell under-temperature).

ESS warnings are tested first when composing the banner message, so a pack
problem is named ahead of a motor one.

The temperature thresholds follow the VCU, which latches `OVERHEAT` and cuts all
current above 80 °C (`kMaxTemperatureC`). `RaceDashboard.qml` holds them once, as
`_driveCutoutC` (80) and `_tempWarnC` (70), and passes them to `TempBar` so the motor dot
changes with the banner (D28).

**Whose report an alert rests on.** A device's reports raise alerts; its silence is
shown by its footer dot and by `--` in place of its readings. So every
motor-controller alert is ANDed with `backend.motorValid`, and the VCU's codes are
cleared in C++ when it goes silent. Without that, a warning raised just before a device
dropped out would stay up, naming a cause nobody is reporting any more.

**From the VCU** (`backend.vcuErrorCode`, `vcuRefusedRequest`, `vcuRefusalReason`):
- **Critical** — any latched fault (`vcu::FaultBit`): the VCU commands zero current. The
  cause line names the most specific bit (pedal and regen inputs first, then motor
  controller timeout, overheat, controller error, CAN, invalid input, output guard).
  Ranked after the motor controller's own causes, which name the real cause behind
  `CONTROLLER_ERROR` when the controller is still talking, and before `BMS FAULT`.
- **Warning** — a refused driver request, lowest priority: `GEAR CHANGE REFUSED` with
  the reason as the action (`STOP FIRST`, `RELEASE THE PEDAL`, …).

Full tables in `docs/ui-layout.md`.

Critical suppresses the warning banner, so only one message shows at a time.
Exact thresholds and message strings are tabulated in `docs/ui-layout.md`.

`backend.debugWarningActive` and `backend.debugCriticalActive` force each layer
for testing, via `W` and `C`.

> The two dashboards hold **copies** of the motor and bus logic. A threshold change
> must be made in both files or the modes will disagree. **`DebugDashboard.qml` knows
> nothing about `essFlags`** and will not show ESS alerts at all — deliberate, since it
> is frozen and unmaintained, but worth knowing before debugging a pack fault in it.

## 7) Dashboard Mode Switching

### Architecture
- Main.qml uses a `Loader` component to dynamically load one of two dashboard variants
- Mode state stored in `dashboardMode` property ("race" or "debug")
- Default mode: "race"

### Toggle Mechanism
- **Current**: press `D` to toggle between modes
- **Future**: physical button on Raspberry Pi GPIO, once the enclosure is decided

### Mode Indicator
- Brief visual feedback (1.5 seconds) appears bottom-right when mode switches
- Shows "RACE MODE" or "DEBUG MODE" text

### Design Intent
- **Race Mode**: Primary driving interface, optimized for race conditions
- **Debug Mode**: Diagnostic/reference view, remains unchanged as Race mode evolves
- Both modes share the same backend data source
- UI changes to Race mode don't affect Debug mode (complete isolation)

## 8) Extension Points

### Adding a decoded CAN message
1. Add the ID constant to `src/WaveSculptorDecoder.h`.
2. Add a `case` to `ws22::decode()` reading the fields at their byte offsets.
   Check the layout against `docs/reference/WaveSculptor22_CAN_Protocol_Reference.md`, not
   against the ESP32 simulator project's `protocol.hpp`, whose struct field order is
   misleading.
3. **Confirm the ID falls inside the kernel filter ranges, and that the frame format
   matches** — currently standard 11-bit `0x400`–`0x41F`, `0x500`–`0x51F`,
   `0x600`–`0x607` and `0x708`–`0x70F`, plus extended 29-bit `0x100`–`0x107` for the
   BMS. Outside them the frame is dropped by the kernel and never arrives, with no
   error. The masks include `CAN_EFF_FLAG`, so a standard entry will not match an
   extended frame sharing its low bits, or vice versa. See `docs/concepts.md` and
   `src/SocketCanReader.cpp`.

   A BMS message goes in `src/BmsDecoder.cpp` instead, and is **big endian** — see
   `docs/reference/LithiumBalance_BMS_CAN_Reference.md` §1 for the bit-to-byte mapping.
   A VCU message goes in `src/VcuDecoder.cpp`, laid out per the canbus repo's
   `json/messages.json`, with its own DLC constant: VCU frames are often shorter than
   8 bytes.
4. Store it in the matching `VehicleData::applyDecoded…Frame()` and add a
   `Q_PROPERTY`. If it comes from a new device, give that device its own watchdog
   rather than relying on `canHealthy`.
5. Add a decoder unit test.

### Outstanding integrations
- **Blinkers and hazard** — no message yet; blocked on the lights owner. The arrows,
  the hazard triangle and the write-rejection rule are in place.
- **BMS** — decoded (`0x100`–`0x102`). `bmsFault` still has no source, and the
  ESS thresholds are unset; see `docs/regulatory-compliance.md` §2.
- **GPS** — liveness only.

### Replacing keyboard input with hardware
Keys are handled in one place, `Main.qml`'s `Keys.onPressed`. GPIO or CAN inputs
should set the same backend properties, except gear, which must arrive through
the CAN ingest path rather than the QML setter.

## 9) Known Constraints and Issues

### Constraints
- QML components must be listed in `CMakeLists.txt` to be packaged.
- Inline components can cause runtime resolution issues; prefer standalone QML
  files for reusable UI blocks.
- `SpeedGauge.qml` imports `QtQuick.Shapes`, so the corresponding runtime module
  must be installed on the Pi even though the shapes it draws are hidden.

### Open issues

**`DebugDashboard.qml` is unreadable.** The child components take colour properties
that RaceDashboard supplies and Debug does not, so they fall back to defaults — a
near-black text colour on a near-black background. Removing day mode did not change
this: the problem is that Debug injects nothing, not that there were two palettes.
Either give it the same plumbing or retire it.

**Alert logic is duplicated** across the two dashboards (see §6).

**`DebugDashboard` lags the race screen's alerts.** It has none of the VCU alerts and
does not gate motor-controller alerts on `motorValid`. Race is the reference.

### Dead code
Decoded and plumbed through, but not displayed anywhere:
- `dspBoardTemp` — passed into `TempBar`, no row renders it
- `busCurrent` and `dcBusAmpHours` — passed into `InfoBar`, not shown
- `motorRpm` — only feeds the hidden RPM text in `SpeedGauge`
- `odometer` on `SpeedGauge` — unused; the footer reads `backend.odometer`
  directly
- `maxSpeed` — only scales the hidden arc

None of it is harmful, but it makes the components look like they show more than
they do.

