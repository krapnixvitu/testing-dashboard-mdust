# Dashboard UI Layout Overview

Audience: team members who need to understand the on-screen layout and meaning,
not the implementation details.

**Reference design: 800 × 480, scaled to fit the panel.** Every pixel figure below is
at that reference size and is multiplied by `RaceDashboard._uiScale` at runtime — 1.0 on
the 5″ (800×480), 1.25 on the 7″ (1024×600). The two panels are nearly the same shape
(1.667 vs 1.707), so it is the same design at two sizes, not two layouts.

Run `--panel 5in` or `--panel 7in` on a desktop to see either exactly. See
`docs/hardware/display-hardware.md`.
Theme: two palettes, night (default) and day, switchable at runtime. Both are
high-contrast for outdoor readability.

> This document describes what is actually on screen today. Where a feature was
> removed but its code still exists (the speed arc, the RPM readout), that is
> noted so nobody goes looking for a rendered element that is switched off.

## Dashboard Modes

The dashboard supports two independent modes:

### Race Mode (Default)
- Primary driving interface, optimized for race conditions
- Default mode on startup
- Will be customized and refined for race-specific needs
- Focus: critical driving information at a glance

### Debug Mode
- Diagnostic and reference view
- Useful for troubleshooting and detailed analysis
- Remains unchanged as Race Mode evolves (frozen reference)

### Switching Between Modes
- **Current**: press `D` to toggle between modes
- **Future**: a physical button once the enclosure is decided
- A brief indicator appears bottom-right showing the active mode, for 1.5 s

**The two modes no longer look alike.** Race Mode was rebuilt around rounded
cards and the current palette. Debug Mode is a frozen copy from before that and
still has the old top bar and flat sidebars.

> **Known issue:** Debug Mode was not updated when theming was added, so its
> child components fall back to their default black text and are largely
> unreadable against the dark background. Race Mode is the only maintained view.

### Keyboard controls (development)

| Key | Effect |
| :--- | :--- |
| `D` | Toggle Race / Debug mode |
| `H` | Toggle hazard lights (both arrows flash together) |
| `W` | Force a warning (action `TEST WARNING`, cause `DEBUG OVERRIDE`) |
| `C` | Force a critical (action `STOP SAFELY`, cause `TEST CRITICAL FAULT`) |
| `←` `→` | Cycle gear D / N / R |
| `Esc` | Quit — kiosk mode only, so a stray Escape cannot kill a dev session |

Gear keys are development-only. On a live CAN bus the backend rejects keyboard
gear writes, so the arrow keys do nothing once real data is flowing.

`W` and `C` force the alert channel on without naming a cause, so the banner falls
back to placeholder text rather than a real one.

## Layout Map — Race Mode

There is **no top bar**. Three rounded cards fill the screen above a slim footer, with
the blinkers overlaid on the top corners of the centre card and the hazard triangle
between them. The pedal bar occupies the right-hand column of the centre card, below
the indicator row.

```
┌────────────────────────────────────────────────────────────┐
│ ┌────────────┐ ┌────────────────────┐ ┌────────────┐       │
│ │ BATTERY    │ │ ◀       ⚠      ▶   │ │ MOTOR      │       │
│ │ [▓▓▓ 60 ]  │ │                ▓▓  │ │  ● 57°C    │       │
│ │  120.0 V   │ │        62      ▓▓  │ │ PACK       │       │
│ │ POWER      │ │       km/h     ══  │ │  ● 31°C    │       │
│ │  1200 W    │ │                ░░  │ │            │       │
│ │ EFFICIENCY │ │     D   N   R  ██  │ │    logo    │       │
│ │  15        │ │               65%  │ │            │       │
│ └────────────┘ └────────────────────┘ └────────────┘       │
├────────────────────────────────────────────────────────────┤
│ ●CAN ●BMS ●MOTOR ●VCU ●GPS ●TELEM        ODO  12.3 km      │
└────────────────────────────────────────────────────────────┘
```

Side cards are 176 px wide (22% of the reference width); the centre card takes the
remaining 400 px. The footer is 48 px tall. All at the reference size — multiply by the
scale for the panel. The width was originally set so `CONTROLLER` and `PACK DELTA V` fit
at a legible font; both labels are gone now, but the width is kept for symmetry with the
left card.

Each side card divides its height into **equal blocks** rather than stacking fixed
heights, so the content always fills the card and can never overflow. This matters
because the Pi has no Segoe UI and falls back to different font metrics.

> **What is deliberately absent.** Controller temperature, pack cell-spread (ΔV), pack
> current and the motor controller's active-limit summary were all removed on 2026-09-07.
> None are mandatory under BWSC Reg. 2.25.1, and none change a decision the driver can make at
> speed — they are race-engineer data and reach the pits over telemetry. The driver's job
> is driving, not interpreting values. Their **warnings** were kept: the heatsink
> banner and the ESS over-current alert both still fire. See
> `docs/regulatory-compliance.md`.

## Blinkers and hazard
Location: overlaid across the top of the centre card — arrows in the two corners,
hazard triangle centred between them and level with them.

- Drawn from SVG files in `assets/images/` (`blinker-left.svg`,
  `blinker-right.svg`, `hazard.svg`).
- All three fade in and out over 150 ms. They do **not** self-flash — each is
  simply on or off, and whatever drives the state controls the rhythm.
- **Hazard** shows a red triangle and is *steady* while engaged. The hazard signal
  itself (Reg. 2.23.12: both indicators flashing at once) is carried by the two arrows, which flash
  **together** rather than alternating. The triangle says "this is hazard, not a
  turn".

Purpose: legal indicators, visible without moving the eyes far from the speed.
Both are mandatory under BWSC Reg. 2.25.1 — see `docs/regulatory-compliance.md`.

## Left Card (Energy / Strategy)
Location: left column, 176 px wide at the reference size.

Top to bottom:

- **BATTERY** — a horizontal **charge bar with the percentage printed inside it**, and
  the bus voltage underneath. The bar maps 80 V (empty) to 150 V (full); its fill is red
  below 20 %, amber below 40 %, otherwise green.

  The number is **always white** and carries no `%` sign — the bar already says it is a
  proportion. White because as the level drops the number ends up over the coloured fill,
  over the dark unfilled remainder, or straddling the boundary between them, and it has
  to stay legible in all three.

  > The percentage is derived from bus voltage against an 80–150 V range — it is **not**
  > the BMS's state of charge, whose output is currently faulty and under investigation.
  > A voltage-derived figure sags under acceleration and recovers when coasting on an
  > unchanged pack, so treat it as indicative. `backend.stateOfCharge` is already decoded
  > and waiting; when the BMS is fixed, one binding in `InfoBar.qml` switches over.

- **POWER** — net power in watts, as a **10-second average republished every 10 s**.
  Instantaneous power is too twitchy to act on, and an average rather than a snapshot
  avoids freezing a transient spike on screen for ten seconds. Blue (`#40C4FF`) when
  negative, meaning regeneration.
- **EFFICIENCY** — watt-hours per kilometre, with a `(Wh/km)` caption. Green
  below 100, amber below 150, red above. Shows `--` before the car has moved
  far enough for the figure to mean anything.

Every number on this card comes from the **motor controller**. While it is silent —
never heard since start-up, or nothing from its own range for 1 s (`backend.motorValid`)
— each one reads `--` and the battery bar has no fill at all (an empty red sliver would
read as a flat battery). So does a value the controller itself sends as NaN. In practice:
**HV off means a left card of dashes**, which is correct, not a fault.

Purpose: energy management and race strategy.

> Bus current, amp-hours and pack current are passed into this card by the backend but
> are not displayed. Pack current still feeds the ESS over-current warning from the C++
> side, and all three still reach the pits over telemetry.

## Centre Card (Speed + Gear)
Location: middle of the screen, largest element.

Elements:

- **Speed** — a very large numeric value (110 px), animated so it eases toward
  new readings rather than jumping. `--` while the motor controller is silent, never a
  `0` that would claim the car is stopped.
- **"km/h"** caption directly beneath it.
- **Team logo** — replaces the speed number while in **Neutral and nearly stopped**.
  Never in Drive or Reverse, at any speed. It appears below 5 km/h and disappears above
  6 km/h; the 1 km/h gap is deliberate, so a speed reading sitting on the boundary cannot
  flicker the logo against the speed number. That hysteresis is `backend.vehicleStopped`,
  the same C++ property the critical takeover is gated on.

  The swap is a **parallel cross-fade over 560 ms**, matching the pedal bar reveal: the
  speed number fades out while the logo fades in. It used to be sequential at 150 ms
  each; at 560 ms that would have made a 1.12 s exchange.

  > `vehicleStopped` starts true and only changes on a speed reading, so with the VCU
  > reporting Neutral and the motor controller silent (HV off) the logo shows. That is
  > the car parked, which is right.
- **Gear indicator** — `D  N  R` in a row. The active letter is larger and fully
  opaque; the other two are dimmed to 20 %. **When no gear is reported at all,
  all three are dimmed**, which is how "unknown" is shown rather than guessing.
  Gear comes from the VCU's `VCUState` (`0x604`, direction byte) every 100 ms, and goes
  back to unknown if the VCU is silent for 1 s.
- **Pedal bar** (`PedalBar.qml`) -- a vertical bar in the right-hand column showing
  accelerator travel against the three one-pedal-drive zones. 56 x 280 px at the
  reference size, starting 13 px below the indicator row. The bar was shortened from
  294 when the alert banner moved to the bottom: the banner covers the lowest ~20 px of
  the cards, and at 294 the percentage readout was clipped on both panels.

  Horizontally it is **centred in the free column to the right of the speed number**,
  not pushed against the card edge: a three-digit speed at 110 px reaches about x 297
  of the card's 400, so the column runs 297-400 and the bar sits 24 px in from the
  right. It therefore does **not** line up with the right blinker's 8 px margin, which
  is deliberate -- it reads better balanced in its own space than aligned with
  something 60 px above it.

  The bands are **regen** (blue `#40C4FF`) at the bottom, **coast** (grey `#454545`)
  above it and **drive** (teal `#007766`) above that, and they **move with speed**, because
  the VCU's one-pedal zones do:

  | Speed | Regen | Coast | Drive |
  | :--- | :--- | :--- | :--- |
  | 10 km/h and up | 0–25 % | 25–35 % | 35–100 % |
  | 7.5 km/h | 0–12.5 % (at half strength) | 12.5–22.5 % | 22.5–100 % |
  | 5 km/h | none | 0–10 % | 10–100 % |
  | 4 km/h | none | 0–5 % | 5–100 % |
  | 3 km/h and below | none | none | 0–100 % |

  Regen shrinks below 10 km/h and is gone at 5 km/h; the coast band shrinks below 5 km/h
  and is gone at 3 km/h; both linearly. So a stopped car pulls away on the first millimetre
  of pedal, and at walking pace the marker sits in whatever zone the car is actually in.
  The boundaries glide over 200 ms, the interval at which speed arrives. The bar used to
  draw the 10 km/h values at every speed (D24), which at walking pace showed regen under
  the marker while the car was driving forward; it follows the VCU since D29.

  The curve is the VCU's (`vehicle_config.hpp` and `one_pedal.hpp` in the VCU repo),
  copied into `src/VcuOnePedal.h` and fed from the motor controller's rpm through the VCU's
  own wheel radius, as the VCU does. `VehicleData` publishes the boundaries as
  `pedalRegenEnd` / `pedalCoastEnd`. While the motor controller is silent they are unknown,
  and the track is drawn plain grey with only the marker on it: an unknown speed is an
  unknown curve, not the full-speed one.

  The track's rounded corners come from a ring in the card colour drawn over the corners
  (`cornerMask`), not from the bands, because any band can be the bottom one and a band a
  few pixels tall cannot carry the radius. Drive was amber until it was
  changed on 2026-09-07: amber means "warning" everywhere else on this dashboard, and
  the pedal being in its normal powered zone is not a warning. The trade is that coast
  and drive are now both dark, so that boundary is separated by hue rather than
  brightness -- worth re-checking on the real panel in daylight. A white marker travels the
  full height and the percentage is printed beneath. The marker is plain white with no
  edging: it had a dark line along its top and bottom while the drive band was amber,
  but every band is dark since drive became teal, so white stands off all three on its
  own. Regen (`#40C4FF`) is the weakest pairing at roughly 1.8:1 against white, versus
  ~4.6:1 on teal and ~6.8:1 on the coast grey — that is the one to re-check on the real
  panel. There are no labels on the bar
  itself -- at speed a colour boundary is faster to read than a word.

  Shown **in Drive only, with the VCU in one-pedal mode and reporting the accelerator
  healthy**, revealed with a 560 ms wipe from the bottom edge upward, the readout fading
  in over the tail of it. In Neutral and Reverse (where the VCU uses plain current
  control) and in the other drive modes the zones do not apply, so showing the scale
  would be misleading rather than merely useless. While the accelerator is faulty the VCU
  sends 0 %, which would read as full regen, so the bar hides then too.

  The position is `VCUPedalState.accelerator` (`0x600`): what the VCU is **using**, after
  its filtering and fault handling, not the raw sensor.

  > The curve in `src/VcuOnePedal.h` is a copy of the VCU's, which implements the actual
  > behaviour. If the two drift apart the bar lies to the driver about where lifting
  > off starts to brake. Change them only together with the VCU's `vehicle_config.hpp`
  > and `one_pedal.hpp`.

Purpose: primary driving focus.

> **Removed but still in the code:** the circular speed arc, its tick marks and
> the RPM readout are all present in `SpeedGauge.qml` with `visible: false`. The
> arc's 0–120 km/h range and the RPM value therefore have no effect on screen.
> The odometer moved to the footer.

## Right Card (Thermal / Battery Health)
Location: right column, 176 px wide at the reference size.

Each temperature row is a label, a coloured status dot and a value in °C:

| Row | Source | Amber above | Red above |
| :--- | :--- | :--- | :--- |
| **MOTOR** | Motor controller | 70 °C | 80 °C |
| **PACK** | BMS, hottest cell | 45 °C | 60 °C |

The motor thresholds are the alert thresholds, which follow the VCU's 80 °C cut-out (see
Alerts, and D28), so the dot and the banner change together.

The two rows sit in the **top half** of the card at their original size. `TempBar.qml`
keeps its block height at a quarter of the card rather than dividing by the row count, so
the rows do not grow into the space below them.

The **bottom half holds the team logo**, fading in over 560 ms to match the pedal bar
reveal. It is dimmed to the same tone as an **unselected gear letter** — expressed as the
same `0.2` opacity those letters use rather than a baked grey, so it stays matched if the
text colour or card background change. Over the `#1E1E1E` card that lands at `#454545`,
measured identical to the `N` and `R` glyphs. It reads as branding rather than competing
with the temperatures above it. It is shown whenever the centre card is *not* showing its own logo — only one is
ever up, and the Neutral one wins. In practice that means it is visible whenever the car
is moving, or in any gear other than Neutral.

> **The logo asset is a recoloured copy.** `mdu-solar-team-logo-white.png` is the
> original `mdu-solar-team-logo.png` with every non-transparent pixel set to `#E0E0E0`,
> matching the card text, and the alpha channel left byte-for-byte untouched so the shape
> and antialiasing are identical. The original is a single flat `rgb(240,112,16)` on
> transparency, which is why a straight channel swap works.
>
> The orange original is kept on disk but is **no longer in `QML_FILES`/`RESOURCES`**, so
> it is not embedded. Recolouring is a rerun of the same channel swap, not an edit of a
> vector file: this is a PNG, not an SVG. Only the blinker and hazard icons are SVGs.

> One predicate drives both, `RaceDashboard._neutralLogoVisible`. `SpeedGauge` no longer
> works its own version out: it takes a `logoVisible` property instead, so there is a
> single owner and the two logos cannot disagree.

Rows with no live source show `--` with a grey dot instead of a colour, so a missing
sensor can never be mistaken for a healthy reading. The PACK rows enter that state
whenever the BMS goes quiet for 3 s, the MOTOR row whenever the motor controller is
silent for 1 s. PACK also shows `--` in the second or so after the BMS is first heard,
until its temperature frame arrives: the BMS's frames come about a second apart, and
the reading is unknown until then, not 0 (D32).

PACK temperature is the **hottest** cell (`CELL_T_MAX_VAL`), the safety-relevant one. The
coldest cell is also decoded as `packTempMin` and feeds the ESS under-temperature warning,
but is not currently displayed.

Purpose: thermal safety and battery health.

> **Removed:** the DSP board temperature row, and the per-flag limit dots
> (`PWM`, `I_M`, `VEL`, …). Active limits are now summarised in the footer
> instead. DSP temperature is still decoded from CAN and passed into this card,
> but nothing displays it.

## Footer (System Status)
Location: bottom of the screen, full width, 32 px tall. Text is always white, so
it stays legible against the dark footer in both themes.

**Left — six health dots.** Every one answers the same question: **is this device alive
and healthy?** So a red dot means one thing to the driver — tell the pits. No
interpretation is asked for at speed.

| Dot | Device | Green when | Red when |
| :--- | :--- | :--- | :--- |
| **CAN** | The bus itself | Any frame in the last 500 ms | Nothing for 500 ms, or never |
| **BMS** | Lithium Balance pack | BMS frames within 3 s | Heard, then silent for 3 s; or `bmsFault` (no source yet) |
| **MOTOR** | WaveSculptor controller | A frame from its **own** range (`0x400`–`0x41F`) in the last 1 s | Heard, then silent for 1 s |
| **VCU** | Vehicle control unit | Its own status frames (`0x600`, `0x603`–`0x605`) in the last 1 s, no fault, **ready to drive** | A latched fault (`VCUError.error_code`), the FAULT state, or heard then silent for 1 s. **Amber** while it holds the car — see below |
| **GPS** | Logger's GPS (`0x708`–`0x70A`) | A frame within 3 s — liveness only, **not** whether it has a fix | Heard, then silent for 3 s |
| **TELEM** | Telemetry link to the pits | — | **no source — always grey** |

Grey means *never heard*. It is the honest state, and it is why the BMS dot is not green
when nothing is being measured. Red means *was heard and stopped, or reports a fault*.

The MOTOR dot used to share the CAN dot's "any frame" rule. The VCU's drive command
(`0x501`) reaches the bus every 10 ms whether the controller is alive or not, so it held
MOTOR green with the controller dead.

**Amber is the VCU's alone, and has one meaning: alive, but holding the car.** It will
not drive until something happens. Set from these `VCUError.warning_code` bits
(`vcu::kWarningsForStatus`):

| Warning | What the VCU is waiting for |
| :--- | :--- |
| `WAIT_NEUTRAL` | Neutral to be selected (startup) |
| `WAIT_PEDAL_RELEASE` | The gas to be released (startup, or the motor controller reconnecting) |
| `WAIT_STANDSTILL` | The car to stop (startup, or the motor controller reconnecting) |
| `WAIT_MOTOR_CONTROLLER` | The motor controller to be heard and accepted |
| `PEDAL_COMMAND_NOT_HEARD` | A pedal signal over CAN (gas is held at 0 until one arrives) |

So at power-on the VCU dot normally goes amber, then green once the driver selects
Neutral with the pedal released: green means *ready to drive*. The other warnings are
left out because the car drives normally with them set: the three motor-controller
limit warnings (race strategy, for the pits), `REGEN_NOT_HEARD` (only "no regen limit
applied", and permanent if the driver dashboard does not send `DashboardRegen`),
`PEDAL_COMMAND_IGNORED`, `BOTH_PEDALS` and `CONTROL_LOOP_OVERRUN`. All of them stay
readable in `vcuWarningCode` for the debug screen.

**Right — odometer**, as `ODO  12.3 km`, or `ODO  -- km` while the motor controller
(its source) is silent.

Purpose: background diagnostics that never compete with the speed for attention.

> **Removed:** the motor controller's active-limit summary used to sit in the centre.
> Controller limits are race-strategy information and go to the pits, not to the driver.
> The Motor dot stopped going amber for limiting at the same time — it is now a liveness
> indicator like the others.

## Alerts

One channel, two severities. A critical always outranks a warning, so the driver is
never shown two competing messages.

Everything appears in **non-content space**. Nothing the regulations require is covered
while the car is moving.

> **Why this moved.** The warning banner used to be a top strip, and at the reference
> size it spanned y `0-68` while the blinker arrows spanned `26-60` and the hazard
> triangle `21-65`. It covered both **completely**, so the direction-indicator and hazard
> verification required by BWSC Reg. 2.25.1 were not displayed at all while any warning was
> up. The critical overlay was worse: full screen at any speed, hiding speed, gear and
> both indicators at the moment the car was in trouble. See
> `docs/regulatory-compliance.md`.

### The background flash

The black between the cards becomes the alert field: amber for a warning, red
(`#FF1744`) for a critical. Peripheral motion is what actually catches the eye, and it
covers nothing.

It **flashes for about 5 seconds, then holds steady at full colour**. A warning can
persist for minutes -- motor temperature over 70 °C through a long climb -- and a border
strobing that whole time becomes noise the driver stops seeing. The flash re-arms when the
alert *identity* changes (a new fault, or a warning escalating to critical), not when a
value merely moves within one condition: `MOTOR 75°C` becoming `MOTOR 76°C` is the same
warning, and does not restart the flash (D31).

### The banner (bottom, over the footer)

`AlertBanner.qml` slides up from the bottom edge, covering the footer. That is the right
thing to cover: device dots and the odometer are our own diagnostics, not regulated
content.

Two lines, **action first**:

```
 ⚠   STOP SAFELY                    ┌────┐
     ESS CELL OVER-TEMPERATURE      │ +2 │
                                    └────┘
```

The action is what has to register in peripheral vision; the cause is there when the
driver glances down or calls it to the pits. `+N` counts additional live faults of the
same tier, so a multiple fault is not silently reduced to one line.

Amber ground with black text for warnings, red with white for criticals — black on
`#FF1744` is unreadable.

### The full-screen takeover (stopped only)

`CriticalOverlay.qml` still exists, but only fires when **`backend.vehicleStopped`** is
true. It hides speed, gear and both indicators, so it is not allowed to appear while the
car is moving.

`vehicleStopped` is computed in C++ with **5/6 km/h hysteresis** — true below 5, false
above 6, holding between. A single threshold would flash the whole display on and off as
the speed wandered across it. Measured against the simulator drive cycle, the takeover
appears for the ~10 s idle phase of each 60 s cycle and nowhere else.

### Critical faults

Priority order. `BMS FAULT` is deliberately **last**: it is the fallback for "something is
wrong and nothing more specific matched", not a headline.

| Condition | Cause line | Action |
| :--- | :--- | :--- |
| Cell temperature above the ESS limit | `ESS CELL OVER-TEMPERATURE` | `STOP SAFELY` |
| Cell voltage above the ESS limit | `ESS CELL OVER-VOLTAGE` | `STOP SAFELY` |
| Cell voltage below the ESS limit | `ESS CELL UNDER-VOLTAGE` | `STOP SAFELY` |
| Pack current above the ESS limit | `ESS OVER-CURRENT` | `STOP SAFELY` |
| Motor temperature above 80 °C | `MOTOR OVERHEAT` | `STOP SAFELY` |
| Heat sink temperature above 80 °C | `HEATSINK OVERHEAT` | `STOP SAFELY` |
| Hardware over-current | `HARDWARE OVER-CURRENT` | `STOP SAFELY` |
| Software over-current | `SOFTWARE OVER-CURRENT` | `STOP SAFELY` |
| DC bus over-voltage | `DC BUS OVER-VOLTAGE` | `STOP SAFELY` |
| IGBT desaturation fault | `IGBT DESAT FAULT` | `STOP SAFELY` |
| VCU latched fault (`VCUError.error_code`) — cause below | e.g. `PEDAL SENSOR FAULT` | `STOP SAFELY` |
| BMS fault (fallback) | `BMS FAULT` | `STOP SAFELY` |

**Temperature thresholds follow the VCU** (D28). Above 80 °C at the motor, heat sink or
DSP board the VCU latches `OVERHEAT` and cuts all current, so 80 °C is where the dashboard
goes critical too, and it warns from 70 °C so the driver can ease off before the car
stops. It used to warn at 80 and go critical at 100: the warning arrived as the car was
already losing drive, and the critical never showed. When the VCU is talking it raises
`DRIVE OVERHEAT` at the same moment; the dashboard's own `MOTOR OVERHEAT` or
`HEATSINK OVERHEAT` ranks above it as the more specific cause, with the other counted in
"+1", and still fires if the VCU is silent. Both numbers live in `RaceDashboard.qml`
(`_driveCutoutC`, `_tempWarnC`) and change together with the VCU's `kMaxTemperatureC`.
Whether 80 °C is the right limit is an open question for the VCU owner.

Each line has **2 °C of hysteresis** (D31): the warning comes on above 70 °C and goes off
below 68 °C, the critical comes on above 80 °C and drops back to the warning below 78 °C.
Without it a reading sitting on a line, with ordinary sensor noise, flickered the banner
about once a second. The MOTOR dot uses the plain thresholds.

A VCU fault means it commands **zero current**: the car has no propulsion until a reset
at standstill. The cause line names the most specific bit set, in this order:

| `error_code` bit | Cause line |
| :--- | :--- |
| 9 `PEDAL_SENSOR` | `PEDAL SENSOR FAULT` |
| 10 `PEDAL_DISCONNECTED` | `PEDAL DISCONNECTED` |
| 11 `PEDAL_COMMAND_TIMEOUT` | `PEDAL SIGNAL LOST` |
| 12 `REGEN_SENSOR` | `REGEN SENSOR FAULT` |
| 8 `TIMEOUT` (motor controller silent 4 s) | `MOTOR CONTROLLER LOST` |
| 6 `OVERHEAT` (motor, heat sink or DSP above 80 °C) | `DRIVE OVERHEAT` |
| 0 `CONTROLLER_ERROR` | `MOTOR CONTROLLER FAULT` |
| 7 `CAN` (restart only) | `VCU CAN FAILURE` |
| 13 `INVALID_INPUT` | `VCU INVALID INPUT` |
| 14 `OUTPUT_GUARD` | `VCU OUTPUT GUARD` |
| anything else | `VCU FAULT` |

The motor controller's own causes rank above the VCU's, because when the controller is
still talking they name the real cause behind `CONTROLLER_ERROR`. Bits 1–5 are retired
(interface v1) and are dropped in C++.

> **Parked with a latched VCU fault, the screen is the full-screen takeover** until the
> VCU is reset — by design, since the car cannot drive, but worth knowing before a demo.

Every action is the same because BWSC Reg. 2.5.5 requires the BMS to keep the cells inside
their limits, so it will isolate the pack: the car is losing propulsion regardless, and the
job is to get off the road safely. The field is
per-fault so one wanting different advice does not need the structure changed.

### Warnings

| Condition | Cause line | Action |
| :--- | :--- | :--- |
| Cell voltage low | `LOW CELL VOLTAGE` | `LIFT THROTTLE` |
| Pack current high | `HIGH PACK CURRENT` | `REDUCE POWER` |
| Cell voltage high | `HIGH CELL VOLTAGE` | `EASE REGEN` |
| Cell temperature high | `PACK HOT` | `REDUCE POWER` |
| Cell temperature low | `PACK COLD` | `EXPECT LOW POWER` |
| Motor temperature 70–80 °C | `MOTOR n°C` | `REDUCE POWER` |
| Heat sink temperature 70–80 °C | `HEATSINK HOT` | `REDUCE POWER` |
| Bus voltage lower limit active | `LOW BUS VOLTAGE` | `REDUCE POWER` |
| Motor over-speed | `MOTOR OVER SPEED` | `REDUCE SPEED` |
| 15 V rail under-voltage | `15V RAIL UNDER-VOLTAGE` | `TELL THE PITS` |
| Bad motor position hall sequence | `BAD HALL SEQUENCE` | `TELL THE PITS` |
| The VCU refused a driver request (last, lowest priority) | `GEAR CHANGE REFUSED`, `DRIVE MODE REFUSED`, `CRUISE REFUSED`, `PARK REFUSED`, `PIT LIMITER REFUSED`, `RESET REFUSED` | By reason: `STOP FIRST`, `RELEASE THE PEDAL`, `SELECT DRIVE FIRST`, `NOT IN THIS STATE`, `FAULT STILL PRESENT`, else `TELL THE PITS` |

Faults the driver cannot act on say `TELL THE PITS` rather than inventing an instruction.

**A refusal is feedback, not a fault.** The driver pressed a button on the driver
dashboard and nothing happened; the banner says why. The VCU holds a refusal in
`VCUError` for 1 s; the dashboard keeps it about 2 s longer so it can be read at a glance.

**Every motor-controller alert is gated on `motorValid`.** When the controller goes quiet
its last temperatures and flags are history: the readings blank to `--` and the alerts
built on them clear. Its silence is shown by the red MOTOR dot (and, after 4 s, by the
VCU's `MOTOR CONTROLLER LOST` fault). The same rule for the VCU: its codes clear when it
goes silent. **A device's reports raise alerts; its silence shows on its dot.**

Motor and bus conditions come from the motor controller's status message — see
`docs/reference/WaveSculptor22_CAN_Protocol_Reference.md` for the bit definitions. The ESS rows come
from the BMS, via `backend.essFlags`.

> **The ESS rows cannot fire yet.** Their thresholds live in `src/BmsLimits.h` and are
> unset until the BMS Operational Limits are exported, so every ESS comparison is false.
> The five ESS warnings are listed above because the mapping is decided and wired, not
> because they are live. See `docs/regulatory-compliance.md` §2.

ESS warnings are ordered ahead of the motor ones in the banner: the pack is what the
driver can least afford to lose, and each ESS message names the action that recovers it.

## Debug Mode Layout

A frozen copy of the pre-theme design, kept as a reference. It differs from Race
Mode in several ways:

- Has a **36 px top bar** with text-glyph blinker arrows and a dim
  "MDU SOLAR TEAM" title.
- **No cards** — the sidebars sit directly on the background, divided by thin
  vertical lines.
- Footer shows only the **CAN** dot, a pipe-separated limit list
  (`LIMITING: PWM | I_MOT | …`) and **bus current** on the right.

As noted above, it currently renders most of its numbers in near-black and is
not usable as-is.

## Colour & Units Legend

### Semantic colours
- **Green** — normal / safe
- **Amber** — warning, or the controller actively limiting
- **Red** — critical
- **Blue** — regeneration or charging (negative power/current)
- **Teal** — the powered zone of the pedal bar. Deliberately not amber, which would
  read as a warning when the pedal is doing something entirely normal
- **Grey** — two different greys, and the difference is load-bearing:
  - `#6B7280` means **no data source; value unknown**
  - `#454545` is the **dim/inactive** tone — unselected gear letters, the right-card
    team logo, and the pedal bar's coast band. Coasting is a real state, not a missing
    one, so it must not borrow the "no data" grey.

  The dim tone is never written as a hex literal: it is `textColor` at `0.2` opacity over
  the `#1E1E1E` card, which resolves to `#454545`. All three are expressed that way so
  they stay matched if the text colour or card background change. Measured identical at
  `(69,69,69)`.

### Palette

There is **one palette**. A light "day" theme existed until 2026-09-10, toggled with
`M`; it was removed because the car is driven with the screen shaded, nothing ever
selected it in anger, and every colour on the dashboard carried two values of which only
one was ever seen.

| Element | Colour |
| :--- | :--- |
| Screen background | `#000000` |
| Card background | `#1E1E1E` |
| Primary text | `#E0E0E0` |
| Accent green | `#00E676` |
| Footer background | `#121212` |
| Footer text | `#FFFFFF` |

Plus amber (`#FFB300`), red (`#FF1744`), blue (`#40C4FF`), teal (`#007766`) and the two
greys above.

### Units
- Speed: km/h
- Power: W
- Voltage: V
- Current: A
- Temperature: °C
- Energy: Ah, Wh/km
- Cell imbalance: V (three decimals)
