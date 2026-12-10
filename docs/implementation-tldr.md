# Implementation TLDR (Quick Reference)

- App entry: `main.cpp` loads `qrc:/SolarDashboard/qml/Main.qml`.
- QML files are packaged via `qt_add_qml_module` in `CMakeLists.txt`.
- `VehicleData` (C++, `src/`) is the data source, exposed to QML as the context property `backend`.
- Three decoders: `WaveSculptorDecoder` (standard 11-bit IDs, little endian), `BmsDecoder` (extended 29-bit IDs, big endian) and `VcuDecoder` (standard IDs `0x600`–`0x607`, little endian, **frames of 6 and 7 bytes**). `SocketCanReader` routes on `CAN_EFF_FLAG`, then on the sender's ID range; each decoder refuses a frame shorter than its message.
- Liveness is per device: `canHealthy` is "any frame in 500 ms", `motorValid` is "a frame from the motor controller's own range in 1 s". Motor-controller readings start as NaN (never heard) and the race screen shows `--` for anything non-finite or from a silent controller.
- Gear (`VCUState`, `0x604`) and pedal position (`VCUPedalState`, `0x600`) come from the VCU. Layouts: the canbus repo's `json/messages.json`; meaning: `docs/vcu-can-spec.md` in the VCU repo. The dashboard only listens.
- Alerts rest on what a device reports; its silence shows on its footer dot. Motor-controller alerts are gated on `motorValid`. A latched VCU fault is a critical (`STOP SAFELY`, named cause), a refused driver request a ~3 s warning, and the VCU dot is amber while the VCU holds the car (waiting for Neutral, pedal release, standstill…).
- ESS thresholds live in `src/BmsLimits.h` and are unset (NaN) until the BMS Operational Limits are exported, so no ESS alert can fire yet.
- It is fed by `SocketCanReader` (Linux, real CAN) or `VehicleSimulator` (mock); QML cannot tell which.
- `MockBackend.qml` was deleted in Phase 2; its drive-cycle logic moved into `VehicleSimulator`.
- `Main.qml` is a mode controller that loads `RaceDashboard.qml` or `DebugDashboard.qml` via Loader.
- Mode switching: Press 'D' key to toggle between Race and Debug modes (still keyboard; a physical input is a Phase 3 decision).
- Dashboard variants:
  - `RaceDashboard.qml`: race-focused dashboard (default), will be customized for driving
  - `DebugDashboard.qml`: debug/diagnostic dashboard, frozen reference copy
- UI components (used by both dashboards):
  - `SpeedGauge.qml`: speed arc + RPM + odometer
  - `InfoBar.qml`: battery/power/efficiency
  - `TempBar.qml`: temps + limits (uses `TempReadout.qml`)
  - `CriticalOverlay.qml`: full-screen critical alert, only when `backend.vehicleStopped`
  - `AlertBanner.qml`: bottom alert banner over the footer, both severities
  - `WarningTriangle.qml`: the warning triangle, drawn (U+26A0 is a colour emoji on Windows)
  - `ArrowIndicator.qml` / `HazardIndicator.qml`: blinker arrows and the hazard triangle
  - `PedalBar.qml`: one-pedal-drive pedal position, in the centre card. Shown in Drive,
    with the VCU in one-pedal mode and its accelerator reported healthy. Zones move with
    speed, as the VCU's do (25 / 35 % from 10 km/h, none when stopped); the curve is
    `src/VcuOnePedal.h`, a copy of the VCU's
- Build: `cmake -B build -G "MinGW Makefiles"` then `cmake --build build`. Qt 6.10.1 is at `Z:/Qt/6.10.1/mingw_64` and already on `PATH`.
- Tests: `cmake -B build -DBUILD_TESTING=ON` then `ctest --test-dir build`. Four suites: `decoder`, `vehicledata`, `bmsdecoder`, `vcudecoder`.
- Flags: `--can-interface <name>` (default `can0`), `--simulate` to force the simulator, `--kiosk` for borderless fullscreen with the cursor hidden (in-car display; `Esc` quits, only wired up in this mode), `--panel 5in|7in` to lock the window to a candidate display's exact geometry.
- Windows has no SocketCAN, so it always falls back to the simulator. **On Linux it never
  does**: a CAN interface that will not open shows a dead bus and is retried every 2 s (D30).
- Alerts never cover speed, gear or the indicators while moving. The old top banner
  covered the blinkers and hazard triangle completely; the full-screen critical overlay
  covered everything. `vehicleStopped` (C++, 5/6 km/h hysteresis) gates the takeover.
- Qt versions differ by machine: dev is **6.10.1**, the Pi is **6.8.2** (Trixie). Qt 6.7
  features are safe; check `qmake6 -query QT_VERSION` before assuming anything newer.
- Sizes are written as `px(n)` against an 800x480 reference. Anything that *moves* also
  needs snapping to device pixels (`Screen.devicePixelRatio`), not logical ones -- see
  the marker in `PedalBar.qml`.
- Pi/CAN hardware bring-up: see `docs/hardware/pi-setup.md`.
