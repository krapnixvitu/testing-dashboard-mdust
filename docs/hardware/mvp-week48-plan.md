# MVP Plan — Dashboard Running in the Car by End of Week 48

Written Fri 13 Nov 2026. **Target: Sun 29 Nov 2026** (end of ISO week 48).

The MVP is the first prototype: the Pi and a screen powered from the car's 12 V, reading
the real CAN bus, and showing a driver screen plus a debug screen. The car has no other
telemetry yet, so **the dashboard is also the team's debugging tool**.

Hardware comes first because parts have lead times and the software cannot be tested on
the real bus until the wiring exists. Software follows in §7.

This is a plan for a bench-and-car prototype, not the competition installation. The
competition requirements (`wiring.md`) still apply later; where the MVP takes a shortcut,
it says so.

### Status and decisions (updated Thu 26 Nov 2026)

These apply to the MVP only and supersede the options discussed further down. The
competition dashboard is a separate design. Every decision here is also logged, with who
made it and why, in [`../decisions.md`](../decisions.md); add new ones there too.

| Topic | Decided / current state |
| :--- | :--- |
| People | Juan Garcia (lead), Sara Zrno. |
| Display | **Riverdi 7″ `RVT70HSHNWN00`.** The 5″ `RVT50HQHNWN00` is a spare, with no frame planned for it. |
| Display frame and bracket | **3D printed**, no other material. **Mousa** (mechanics) is designing it (25 Nov). A taped-down panel is not acceptable in the car, so the frame is needed before the in-car test. |
| Pi box (25 Nov) | **One 3D-printed box holds the whole Pi side:** the buck converter, the Pi 4 (still in its Joy-it case with the fans), the CAN HAT (on the box floor, wired by jumpers since 26 Nov), the CAN pass-through perfboard, and the CAN IN and OUT connectors. **Juan and Sara design the inside** (layout, connections, ease of work), taking that over from Mousa. **Mousa designs the outside** (how it mounts in the car) from their inside design. Mousa already has an inside design; Juan has asked where it is, to continue from it or start over. |
| Pi box design (26 Nov) | Designed as code in the **mdust-cad** repo, project `dashboard-pi-box`: brief, decisions and model. Printed on Juan's Creality K2 Plus: **PLA for the MVP** (30 Nov: a few winter weeks, the car barely driven), ASA for the race version (PLA softens at 55–60 °C). **Every cable leaves through one wall** (CAN IN and OUT, HDMI, 12 V, ground, panel ground), so where the box sits in the car can be decided later. Design done Fri 27 Nov, fitted by Sun 29 Nov, Tue 1 Dec at the latest. **Plain screws (27 Nov):** the boards screw straight into the box's printed posts, so the first box waits for no parts; brass heat-set inserts come with the next version (§5, "Pi box hardware"). |
| HAT connection (26 Nov) | **No ribbon.** The 40-way ribbon's plug is wider than the opening in the Joy-it heatsink over the GPIO header. **Eight jumper wires** go from Pi pins 17–26 to the same pins on the HAT, which sits on the box floor (§2, "GPIO pin budget"). |
| Wiring split (25 Nov) | **Juan** wires everything inside the dashboard that does not connect to the car or other subsystems (GND WAGO, buck → Pi, panel pigtail, HDMI, jumper wires → HAT, the CAN board and its HAT lead). **Valentina** wires everything that connects to the car: the two fuse slots with their fuses and flat receptacles, the ground connection, and the CAN cables between devices. She has the Dashboard MVP Wiring diagram. |
| Parts | Electrokit order and the local parts (fuses, wire, heat shrink, cable ties) all received. |
| Spares | No spare Pi. |
| Where it is | Built at home until the week 48 delivery, then kept in ST Studio. |
| Subsystem folder | Teams: [Juan Production System / Dashboard](https://studentmdh.sharepoint.com/:f:/r/sites/MDUSolarTeam/Delade%20dokument/Juan%20Production%20System/Dashboard?d=wf01a78ed6836411080dc312dc58c9ecc&csf=1&web=1&e=c9A8Z6), holding the JuanPaper. |
| Meetings | None during the MVP; progress tracked in ClickUp. |
| CAN topology (24 Nov) | **Daisy chain:** every device has a CAN **in** and a CAN **out** connector, and the bus passes through each device. There are no stubs to a backbone. See §4.3. |
| CAN connector (24 Nov) | **Würth WR-MPC3**, 2×3, 3.00 mm pitch. The cable side uses receptacle housing `662006113322` with WR-MPC3 crimp contacts. Housings, male and female contacts are in ST Studio. |
| CAN cable (24 Nov) | **LAPP UNITRONIC BUS PB FD P `2170222`**, violet: one twisted pair (red, green), 0.25 mm² (24 AWG), aluminium foil plus tinned-copper braid. **No ground core.** It is a Profibus cable rated 150 Ω; CAN expects 120 Ω, which is acceptable over car-length runs at 500 kbit/s. Keep the terminators at 120 Ω. |
| CAN pinout (24 Nov) | The team's chart from Ludwig (VCU / telemetry), revised 20 Nov: §4.4. The dashboard follows the **VCU v2 ("rätt")** layout. Checked against the WaveSculptor 22. **The dashboard works at any position in the chain** (Valentina, 25 Nov); only the HAT's 120 Ω switch depends on it. |
| 12 V feed (24 Nov) | From the car's **fuse box** (about 8 fused outputs), not the inline holder. The inline holder stays for the bench supply. **Two slots (Valentina, 25 Nov):** one 3 A slot for the panel, one 3 A slot for the buck, so no + WAGO split. **The fuse holder takes standard ("Midi") blade fuses** (3–40 A, flat-pin terminals, 153 × 52 × 42.5 mm), so the car needs **standard-size 3 A fuses**; our 3 A MINI fuses fit only the bench inline holder. |
| Ground (25 Nov) | Where the dashboard's GND connects in the car, and with what terminal: **open.** Valentina has not got to it yet and will come back. |
| CAN-H colour (26 Nov) | **Red = CAN-H, green = CAN-L** on the LAPP cable (Vilma, group leader). Probably not a team-wide standard, but every dashboard cable follows it, and so does the short lead from the pass-through board to the HAT. |

---

## 1 What is on hand today

| Item | Status |
| :--- | :--- |
| Raspberry Pi 4 Model B (2 GB) | Boots Raspberry Pi OS. Dashboard bring-up at Stage 1 (`pi-setup.md`). |
| Joy-it aluminium "armor" case, two fans | Fitted. Fans take **5 V and GND from the GPIO header**; nothing else uses GPIO. |
| MCP2515 module, TJA1050 swapped for an SN65HVD23x | Hand-modified, **never tested**. **Not on the MVP path**: the Waveshare HAT is used instead (§4). Test it later (Appendix A). |
| Riverdi 7″ `RVT70HSHNWN00` and 5″ `RVT50HQHNWN00`, **frameless** | Bought (`display-hardware.md`). The 7″ is the MVP display; the 5″ is a spare. |
| AliExpress HDMI screen | Used for testing. Micro-USB power, HDMI, on/off switch, no touch. |
| Purple shielded CAN cable, 2×3 connectors | In the team room, details unconfirmed (§6). |

---

## 2 How it all connects

```
  Car 12 V (LV bus)
      │
   [inline fuse 3 A]                       ← first thing after the 12 V tap
      │
      ├──────────────────────────────► Riverdi panel, DC jack (7–30 V / 7–36 V)
      │
      └──► [12 V → 5 V buck, ≥ 3 A] ──► Pi 4 USB-C  (5.1 V)
                                          │
                                          ├─ GPIO pin 4 (5 V) + pin 6 (GND) ─► case fans
                                          ├─ micro-HDMI 0 ───────────────────► panel HDMI
                                          └─ SPI0 + GPIO25 ──► CAN board ──► CANH / CANL / GND
                                                                                  │
                                                               stub to the car's CAN backbone
```

### Connection list (24 Nov)

Every physical joint in the car installation, from the source outward. "Have" means the
part is on hand (Electrokit order, local pick-up or ST Studio); **"Need"** means it still
has to be found or bought.

| # | From | Joint / connector | Wire | To | Parts |
| :--- | :--- | :--- | :--- | :--- | :--- |
| P1a | Fuse slot 1 (3 A **standard** blade fuse) | **Female flat receptacle** (insulated, crimped) on the holder's flat-pin terminal | DC pigtail red | Riverdi 7″ DC jack + (5.5 × 2.1, centre +) | Have: DC cable 2.1/5.5 to open end. **Valentina:** standard-size 3 A blade fuse and flat receptacle (car side) |
| P1b | Fuse slot 2 (3 A standard blade fuse) | Female flat receptacle, as P1a | Red, 0.75–1 mm² | EKM006 buck VIN screw terminal | Have: wire. Valentina: fuse and receptacle. Ours: a ferrule at the buck end |
| P2 | Car LV ground point | Per the harness (ring terminal, ground bus, …); **asked of Valentina 25 Nov, pending** | Black, 0.75–1 mm² | GND WAGO 221-415 (common ground) | **Valentina** (car side) |
| P4 | GND WAGO | Lever | DC pigtail black | Riverdi 7″ DC jack − | Same cable as P1a. Check the centre is + |
| P5 | GND WAGO | Lever → buck GND screw terminal | Black, 0.75–1 mm² | EKM006 buck input GND | Have. Ferrule on the screw-terminal end |
| P6 | Buck VOUT / GND (5 V: VSEL bridged or jumpered) | Screw terminals | USB-C adapter lead, cut to about 10 cm (the box layout sets the length) | Pi 4 USB-C | Have: USB-C → 5.5×2.1 cable, DC plug cut off. Ferrules on the screw-terminal ends |
| P7 | Pi micro-HDMI 0 | Plug | HDMI cable 1 m | Riverdi HDMI | Have. Strain relief at both ends |
| P8 | Pi GPIO pins 17–26 | Dupont jumper housings, pushed onto the pins | 8 single jumper wires, 10–15 cm, tied together as one block | CAN HAT pins 17–26, plugged on from above | Have: jumper wires. Pi pin N to HAT pin N (§2). Mark the pin 17 end; check before fitting the HAT (§8) |
| P9 | Pi GPIO pins 4 / 6 | Existing jumpers | — | Case fans | Already fitted |
| C1 | HAT CAN_H / CAN_L screw terminal | **Screwed, with ferrules**, not soldered, so it can be removed | Short twisted pair, < 0.3 m: red CAN-H, green CAN-L | Pass-through board pins 4 (CAN-H) / 5 (CAN-L) | **Need:** ferrules 0.25–0.5 mm² |
| C2 | Pass-through board pin 2 (GND) | Solder / lever | Black | GND WAGO | **Optional.** P2 already gives the dashboard the same LV ground. Fit only if Valentina says CAN pin 2 is not the same LV ground |
| C3 | Pass-through IN / OUT connectors | WR-MPC3 2×3 (§4.4) | LAPP 2170222 | Neighbouring devices | **Last hardware step.** Works at any position in the chain |

**Two fuse slots (Valentina, 25 Nov)**, so the panel and the buck each get their own 3 A
fuse (P1a, P1b) and there is no + WAGO; a short in one does not cut the other. The GND
WAGO still joins the grounds (P2, P4, P5, optional C2). The car's fuse holder
takes **standard ("Midi") blade fuses**, so buy standard-size 3 A fuses; the MINI ones
are for the bench inline holder only.

**The GND WAGO is inside the Pi box (26 Nov).** So two things run between the box and the
panel: the HDMI cable (P7) and the DC pigtail's black core (P4). The pigtail's red core
(P1a) goes straight from fuse slot 1 to the panel and never enters the box. If only HDMI
should leave the box, the panel's ground could go to the car's ground point instead, but
that is a wiring change to agree with Valentina.

**Why C2 is optional.** The CAN transceiver needs its ground within a few volts of the
bus's ground. Every LV device, the dashboard included through P2, already shares the car's
one LV ground, and pin 2 on the CAN connector is that same ground (the return of the
chain's +12 V on pin 1). So the reference exists without C2. Without any shared ground,
the dashboard would have no power either, so C2 adds nothing unless pin 2 turns out to be
a separate ground.

On the bench, P1–P2 are the bench supply through the inline fuse holder instead.

### GPIO pin budget

The fans and the CAN HAT share the header without conflict. Since 26 Nov the HAT is wired
by hand with jumper wires (below), so the table is also the wiring list.

| Pin | Used by | Notes |
| :--- | :--- | :--- |
| 4 | Fan + (5 V) | Already wired |
| 6 | Fan − (GND) | Already wired. If wiring the CAN board by hand, use another GND (9, 14, 20 or 25) |
| 1 or 17 | CAN board VCC, **3.3 V** | Never 5 V: the Pi's GPIO is not 5 V tolerant |
| 9 / 14 / 20 / 25 | CAN board GND | |
| 19, 21, 23 | MOSI, MISO, SCLK (SPI0) | |
| 24 | CS (CE0) | |
| 22 | INT (GPIO25) | Matches `interrupt=25` in the overlay |

**How the HAT is wired (26 Nov).** Eight Dupont jumper wires, each from Pi pin N to HAT
pin N, on pins 17 to 26:

| Pin | Signal | Pin | Signal |
| :--- | :--- | :--- | :--- |
| 17 | 3V3 | 18 | empty |
| 19 | MOSI | 20 | GND |
| 21 | MISO | 22 | INT (GPIO25) |
| 23 | SCLK | 24 | CE0 |
| 25 | GND | 26 | empty |

There is no 5 V wire: the HAT runs on 3.3 V. Use single jumpers for now, tied or taped
together so they come off as one block and cannot go back one pin over, and mark the
pin 17 end. A 2×5 housing can replace them later: lift each contact's latch with a
needle to move it across. The HAT's header pins stand about 8 mm above its top (Juan;
Waveshare's model says 8.4), so the wires plug in from above and the HAT sits low on the
floor of the Pi box, held by all four holes. The fans keep pins 4 and 6.

> **The case and a HAT.** The Joy-it armor case covers the top of the board. Check in the
> team room whether the GPIO header is reachable with the case closed (§6). If a HAT
> cannot sit on it, the HAT goes outside the case on a 40-pin GPIO ribbon cable, which is
> fine for the MVP.
>
> **Decided (19 Nov):** the HAT goes on the ribbon, and the Pi and HAT share one
> 3D-printed case so the HAT is held in place. The Pi keeps its Joy-it case inside it.
>
> **Changed (26 Nov): no ribbon.** The GPIO header sits down in an opening in the Joy-it
> heatsink. Dupont housings and the HAT's own socket fit in it, but the ribbon's 40-way
> plug is too wide. The HAT is wired with eight jumper wires instead (above). Fallback if
> the wires fail a shake test: a stacking header (Electrokit 41013127) puts the HAT on top
> of the case. The box then gets about 9 mm taller, the HAT covers part of each fan, and
> the fans move to the buck's 5 V.

### Powering the Pi

Feed the Pi through **USB-C from a 5 V buck converter**, not through the GPIO 5 V pins.
The USB-C input has the Pi's own fuse and protection; the GPIO pins bypass both.

The buck must deliver **≥ 3 A at 5.0–5.2 V**. The recommended part is Electrokit's
**EKM006** module (TI LMR14050, 4–40 V in, 5 A out, 5 V by jumper, measured 5.15 V,
149 SEK, in stock). It has headroom for the Pi plus the fans plus a micro-USB-powered
fallback screen. **Set VSEL for 5 V** with a solder bridge or a jumper, either works:
open gives 3.3 V, shorted gives 5 V. Check the output with a multimeter before the Pi is
connected. The module ships with its screw terminals unsoldered: **solder both on**, one
at each end, wire entries facing outward, and put ferrules on the wires (26 Nov). The
long pin strip is not needed, except the two VSEL pins if a jumper is used.

A **3 A-rated USB-C lead** connects it to the Pi: Electrokit's "USB-C to 5.5×2.1 mm DC
plug, 5 V 3 A" adapter cable, with the DC plug cut off and the two wires screwed into the
buck. **Shorten it to about 10 cm** (26 Nov): in the Pi box the buck sits next to the Pi,
so a 30 cm lead would have to be coiled up inside. Cut it to the length the box layout
gives, not before. The page's warning that it is limited to 500 mA applies
only to USB-PD chargers, which need resistors to negotiate; a buck converter just
supplies 5 V and the Pi draws what it needs. (Electrokit's open-end USB-C cables are
rated 2 A, so they are not used.)

The **under-voltage check**: after a few minutes under load, run `vcgencmd get_throttled`.
`throttled=0x0` is good. Anything else means the supply sags and must be fixed before
anything else, because a sagging supply produces faults that look like software bugs.

Expected draw is roughly 10–15 W total (Pi 3–6 W, panel unknown — **measure it**). At
12 V that is about 1.3 A, so a 3 A fuse fits. Measure the real figure on the bench.

The **regulatory point** for later: in the competition car the supply must come from the
ESS through the LV bus that safe state de-energises (Reg. 2.25.2, 2.28.1, see
`wiring.md` §3). A bench 12 V supply is fine for testing; a power bank is never fine in
the car.

---

## 3 Which screen for the MVP

| | Riverdi 7″ `RVT70HSHNWN00` | Riverdi 5″ `RVT50HQHNWN00` | AliExpress HDMI screen |
| :--- | :--- | :--- | :--- |
| Power | DC jack 5.5 × 2.1 mm, **7–30 V, straight from 12 V** | DC jack 7–36 V **or USB-C** | Micro-USB 5 V, needs the buck's 5 V |
| Brightness | 1000 cd/m², readable in sun | 1000 cd/m² | Unknown, probably ~250–400 cd/m² |
| Resolution | 1024×600 (`--panel 7in`) | 800×480 (`--panel 5in`) | Check (`--panel` or plain fullscreen) |
| Mounting | No frame: 3D-printed frame (decided) | No frame | Bare PCB |
| Brightness control | OSD menu, no software needed | External PWM only | Switch only |
| Connectors in a car | DC jack: locking-ish, can be swapped for a pigtail | DC jack or USB-C | Micro-USB: fragile under vibration |
| On hand | Yes | Yes | Yes |

**Recommendation: use the Riverdi 7″ for the MVP**, with the AliExpress screen as the
fallback. It is not more complex to wire than the AliExpress one: it is an HDMI cable
plus a DC jack, and the DC jack takes 12 V directly, which is exactly the "connect it to
our 12 V" setup wanted for the car. It is also readable in daylight, which the
AliExpress screen probably is not.

**Mounting for the MVP.** Both Riverdi panels are frameless. **Decided (19 Nov): the frame
and bracket are 3D printed.** They must hold the panel by its edges or mounting points rather than by the glass, leave
the HDMI and DC connectors reachable with strain relief, and leave air around the back.
Bench testing can run without the frame, but **the in-car test needs it: a taped-down
panel is not acceptable** (25 Nov). Mousa is designing the frame. The competition mount is a separate design (crash
and vision rules, `wiring.md` §3) and benefits from the MVP showing where the panel
actually has to sit.

Fallback rule: **if the 7″ does not show a picture within an hour of bench work, switch
to the AliExpress screen** and move on. The dashboard's UI scales to either, so nothing
in the software changes. The only Riverdi-specific risk is EDID not offering 1024×600;
the fix is one line in `config.txt` (`display-hardware.md`, "Raspberry Pi bring-up
notes").

What to buy for it: a **5.5 × 2.1 mm** DC barrel plug pigtail (from the 7″ datasheet:
pin 1 VDD, pin 2 GND), and a micro-HDMI-to-HDMI cable if the team's one is not available.

---

## 4 The CAN interface

**Decision (13 Nov): the MVP uses the Waveshare RS485 CAN HAT**, ordered new. The
hand-modified MCP2515 board is set aside: testing it is not worth the time under week 48
pressure. Its test procedure is kept in Appendix A for later.

### 4.1 The Waveshare RS485 CAN HAT

MCP2515 controller + **SN65HVD230** transceiver, 3.3 V logic, CAN on a screw terminal,
120 Ω terminator switched by a DIP switch. Same Linux driver as the old module, so **the
software does not change**; only `config.txt` does:

```
dtparam=spi=on
dtoverlay=mcp2515-can0,oscillator=12000000,interrupt=25,spimaxfrequency=2000000
```

**Read the crystal first.** Current boards have 12 MHz; boards made before August 2019
had 8 MHz (`oscillator=8000000`). A wrong value gives a wrong bitrate, silently.

Update `wiring.md` §2 (crystal value) once the HAT is in use.

### 4.2 Bring-up, in order

1. **Driver and SPI.** `dmesg | grep -i mcp` shows `MCP2515 successfully initialized`.
2. **Loopback.** `pi-setup.md` Stage 3, "Test the chip without using the wires". Proves
   Pi, SPI, overlay and controller.
3. **Second node.** The real test needs another node that acknowledges frames: the
   team's ESP32 motor-controller simulator if it has a working transceiver
   (`pi-setup.md` Stage 4), or the car's bus itself in listen-only mode (§4.3).

That is the whole list. The HAT is a known-good, purpose-built board, so if steps 1–2 pass
the remaining risk is the wiring and the bitrate, which step 3 settles.

### 4.3 Connecting to the car's bus

**The bus is daisy-chained (decided 24 Nov).** Each device has an **in** and an **out**
connector with the same pinout, wired straight through: CANH in ↔ CANH out, CANL in ↔
CANL out, GND in ↔ GND out. The device taps the bus at that point. This is still one
continuous bus, electrically the same as a backbone, so the termination rule does not
change.

**Proposed build: a small pass-through board** (perfboard / stripboard), not a cable
splice. **Scheduled as one of the last hardware steps (24 Nov).** It no longer waits on
anyone: Valentina confirmed on 25 Nov that the dashboard works at any position in the
chain, so the board is the same wherever it ends up. Only the HAT's 120 Ω switch is set
at installation (on only if nothing plugs into the dashboard's OUT).

```
  previous device ──► [WR-MPC3 IN] ══ CANH / CANL / GND ══ [WR-MPC3 OUT] ──► next device
                      └──────────── pass-through board ────────────┘
                                           │
                                           │  short twisted pair + GND, < ~0.3 m
                                           ▼
                         Waveshare HAT screw terminal (CAN_H, CAN_L); GND to the Pi
```

- Two **PCB-mount WR-MPC3 headers** (the in and out) soldered to the board, matching
  pins joined by short solder bridges or wire links. The car's cables plug into them with
  crimped receptacle housings, like the other subsystems. Match the board connectors'
  gender to what the other subsystems use, so any cable fits any device.
- One short twisted pair from the board to the HAT's **CAN_H / CAN_L** screw terminal,
  **screwed in with ferrules, not soldered**, so the HAT can be removed (not the RS485 A/B
  terminals). The HAT has no CAN ground
  terminal, as far as is known: take the bus GND to the Pi's ground (the common GND WAGO,
  C2). The jumper wires' GND on pins 20 and 25 already join the HAT's ground to the
  Pi's. Check the HAT's terminal labels.
- Why a board rather than splicing: the in/out connectors are held mechanically instead
  of hanging on wires, the pass-through stays intact if the dashboard lead is unplugged,
  and a terminator jumper can live on the board if the dashboard ever becomes a chain end.
- **Shield:** the cable has no ground core, so CAN ground goes either through the shield
  or a separate wire. Follow the harness team's convention, and ground the shield at one
  end only unless that convention says otherwise. **Ask Valentina.**
- **Polarity:** CANH to CANH all the way. A swapped pair gives no frames and no error.

- **Termination.** Exactly two 120 Ω on the whole bus, one at each end of the chain. Every
  device, ours included, has a switchable 120 Ω, so any device can be an end: just switch
  it on at the two ends and off everywhere else. The dashboard is a chain end only if
  nothing plugs into its out connector. If it is not an
  end, **turn the HAT's terminator off** (DIP switch).
  Check ≈ 60 Ω across CANH–CANL with the car's LV off.
- **Stub.** The only stub is the lead from the pass-through board to the HAT: keep it
  short (under ~0.3 m at 500 kbit/s).
- **Bitrate.** 500 kbit/s, same as every node. Confirm with the motor-controller and BMS
  owners.
- **Listen before you speak.** Bring the interface up in listen-only mode first, so a
  wrong bitrate cannot disturb the car's bus:
  ```bash
  sudo ip link set can0 type can bitrate 500000 listen-only on
  ```
  Then `candump -ta can0`. Only switch listen-only off once frames arrive cleanly.

### 4.4 The team's CAN pinout (WR-MPC3 2×3)

Source: Ludwig's crimp chart "Krimpning av kablage", revised 2026-11-20, saved as
[`can-crimp-chart.png`](can-crimp-chart.png). It is drawn **from the cable side** (where
the crimp contacts are pushed in), **latch up**; the small numbers are the board's pin
numbers.

**Correct layout ("rätt", VCU v2, Prohelion)**, cable side, latch up:

| | left | middle | right |
| :--- | :--- | :--- | :--- |
| **Top row (latch side)** | 6 · Shield earth, tied to net GND (bare) | 5 · **CAN-L** (blue) | 4 · **CAN-H** (white) |
| **Bottom row** | 3 · Shield (bare) | 2 · **GND** (black) | 1 · **+12 V** (red) |

A variant **without +12 V / GND** leaves pins 1 and 2 empty.

The chart's white and blue are not the LAPP cable's colours. On LAPP `2170222`, the **red
core is CAN-H (pin 4) and the green core is CAN-L (pin 5)** (Vilma, 26 Nov).

**The telemetry and logger boards (printed) are mirrored left–right**, a design error on
those boards: there, pin 6 is CAN-H, pin 4 is shield earth, pin 3 is +12 V and pin 1 is
shield. A cable crimped the same at both ends would therefore put **+12 V onto a shield
pin** and swap CAN-H with shield earth. **A cable end that plugs into a telemetry or
logger board must be crimped mirrored**, following the "speglad" panels of the chart.
Their 2-pin 12 V connector is reversed the same way.

**Reading the chart.** "Wire side, latch up" is the back of the cable plug, where the
crimps are pushed in, held with the latch on top. That is the view while crimping, so a
cable is crimped exactly as drawn. Seen from the front (the mating face), the same plug is
the mirror image; that view is only a trap when drawing a PCB footprint.

**Checked against the WaveSculptor 22 (25 Nov).** The "rätt" layout matches the
WaveSculptor 22's CAN connector position for position, in the same view (wire side,
latch up): Tritium WS22 User's Manual TRI88.004 v4 §8.3–8.5, and Prohelion's "CAN Bus and
Low Voltage" page. The WaveSculptor uses a 6-way Molex Micro-Fit 3.0 with a CAN IN and a
CAN OUT, and +12 V / GND on the connector is its only low-voltage supply (9–15 V). The pin
numbers 1–6 are the team's own; Tritium prints none. Two consequences:

- **The WaveSculptor has no built-in terminator.** If it is a chain end, it needs a plug
  in its spare CAN socket with a 120 Ω resistor crimped between CAN-H and CAN-L (power,
  ground and shield pins left unconnected). The "every device has a switchable 120 Ω"
  rule holds for the team's own boards, not for the WaveSculptor.
- **The shield is earthed at one device only.** Tritium's rule: the shield goes to SHIELD
  (pin 3) on every device, and to SHIELD GROUND (pin 6) on one device only, so the
  network has a single earth point. The dashboard passes both through and earths neither.
  The shield is the LAPP cable's foil and braid (there is no separate shield core): at
  each cable end the braid is twisted into a bare tail and crimped, the "bare" wire in the
  chart. **Ludwig (25 Nov): the earth point is not decided yet, and not every cable in the
  car has a shield**; shielding is currently half done. Nothing changes for the dashboard,
  which passes pins 3 and 6 through either way.

**What this means for the dashboard:**

- Lay out the pass-through board to the **"rätt" (VCU v2)** pinout on both the in and the
  out header. Then a cable to the VCU is straight, and only a cable end that goes into a
  telemetry or logger board is crimped mirrored, as for every other device.
- Join **all six pins** straight across, in ↔ out, so +12 V, GND and both shield pins
  pass through to the next device even though the dashboard taps only CAN-H, CAN-L and
  GND. The dashboard is powered from the fuse box, not from pin 1.
- **Pitch.** WR-MPC3 is 3.00 mm pitch and a standard perfboard is 2.54 mm, so the legs of
  a PCB-mount (male, with legs) WR-MPC3 sit about 0.46 mm off the holes at the outer
  columns and between the rows. **Decided (25 Nov): PCB-mount male connectors (none in the MDU ST room; Juan has two
  at home from an earlier board), legs bent
  slightly to the nearest holes and soldered.** Centre the middle column on a hole, nudge
  the outer legs, and clip off any plastic board-lock pegs that need large holes. **No
  glue (27 Nov, D22):** in the Pi box the plug force goes into the box, not the solder
  joints. Until the box exists, hold the connector's body while plugging in or out. The fallback is a junction board with crimped male cable-housing
  pigtails.
- If a PCB header is used, take its **pin 1 from Würth's PCB footprint**, never from looking at the
  cable side. The chart is the cable-side view, and a footprint read from it comes out
  mirrored: exactly the telemetry boards' mistake.
- Before the first plug-in, check with a multimeter that pin 1 (+12 V) has no
  continuity to any other pin, and that CAN-H/CAN-L land on the HAT's CAN_H/CAN_L.

**Pins 1–2 (+12 V, GND)** carry the chain's 12 V to the devices that need it (most likely
the WaveSculptor 22, which takes its 12 V supply through its CAN connector). The dashboard
passes them through untouched and does not draw from them.

**The cable is unchanged.** The shielded LAPP cable still runs between devices
(previous device → dashboard IN, dashboard OUT → next device). The board only replaces
the joint inside the dashboard, and the lead from the board to the HAT is a few
centimetres of twisted wire.

**Settled 25 Nov:** board connectors are PCB-mount male WR-MPC3 (legs bent and soldered, not
glued since 27 Nov; see above). The dashboard works at any position in the chain (Valentina).

**Settled 26 Nov:** on the LAPP cable, red is CAN-H and green is CAN-L (Vilma, group
leader). It is probably not a team-wide standard, but every cable the dashboard makes
uses it. The colour itself does not matter, only that every cable uses the same rule.

**Still open** (ClickUp task "CAN pinout"): where the chain's ends are, so the right two
devices switch on their 120 Ω (the WaveSculptor 22 needs a resistor plug instead).
Bitrate 500 kbit/s expected.

---

## 5 Shopping list

> **Status (19 Nov):** everything below except item 14 has been received.
>
> **28 Nov:** the Pi box hardware (items 15–23) is not bought yet, except the two tapes.
>
> **29 Nov:** the team room has none of these screws (M4 and larger only). Order items 15,
> 16, 18 (8 mm) and 19 from Electrokit, all in stock on 29 Nov, and get the Pi's 14 mm
> screws from Bauhaus or cut down a 16 (item 18).
>
> **30 Nov:** ordered from Electrokit (Juan), expected about Wed 2 Dec: items 15, 16,
> 18 (8 mm) and 19, plus a 330-piece screw kit (art. 41023200) for the ears (item 20).
> Juan is picking up the Pi's 14 mm screws at Bauhaus the same day (item 18).
>
> **30 Nov, later:** Juan bought all the box's screws at Bauhaus: M2×5 pan head (buck),
> M2.5×10 pan head (CAN HAT and clamp), M2.5 washers, M2.5×10 countersunk (lid), M2.5×14
> countersunk (Pi), and M3×5 for the printer test piece. The model was changed the same
> day to take them (mdust-cad #9 and #14), so the Electrokit screws (items 15, 16, 18 at
> 8 mm, and 19) are no longer needed and can be cancelled. The 330-piece kit is still
> needed: it has the ears' M3 screws, nuts and washers (item 20).
>
> **30 Nov, evening:** Thea (mechanical team, who mounts the box with Mousa) screws the
> box to a wooden board with her own 4 mm wood screws, so the ears' holes are now 4.5 mm,
> further from the wall and nearer the middle of each end (mdust-cad #9). The 330-piece kit
> is then not needed for the ears either, and nothing else in the box uses it (item 20).

Prices from Electrokit on 13 Nov 2026, incl. VAT. Electrokit states 1–3 weekdays
delivery: **an order placed tonight or this weekend ships Monday 16 Nov and should
arrive Tue 17 – Wed 18 Nov**, leaving all of weeks 47 and 48. Kjell & Company and Biltema
have stores, so their items can be picked up the same day.

### Order now (Electrokit, one order)

Every link below has been checked against what the plan needs.

| # | Item | Qty | Price | Notes |
| :--- | :--- | :--- | :--- | :--- |
| 1 | [RS485 CAN HAT for Raspberry Pi](https://www.electrokit.com/en/rs485-can-bus-hat-for-raspberry-pi) (Waveshare) | 1 | 179 SEK | The CAN board for the MVP (§4). |
| 2 | [DC/DC step-down 3.3 V/5 V 5 A](https://www.electrokit.com/en/dcdc-omvandlare-step-down-3.3v/5v-5a) (EKM006) | 2 | 2 × 142 SEK | 12 V → 5 V for the Pi; one spare. Set 5 V with a solder bridge or jumper (§2). |
| 3 | [HDMI cable, HDMI to micro-HDMI, 1 m](https://www.electrokit.com/hdmi-kabel-hane-micro-hane-1m-svart) | 1 | 69 SEK | Micro-HDMI (type D) to full-size HDMI, correct for the Pi 4. |
| 4 | [DC cable 2.1/5.5 mm male to open end, 2 m, red/black](https://www.electrokit.com/dc-kabel-2.1/5.5mm-hane-till-open-end-2m-svart/rod) | 1 | 22 SEK | Panel power from 12 V. 3 A max. Coil the spare length for now; cut it for the car. **Check polarity with a multimeter**: centre should be + (datasheet pin 1 VDD). The [0.3 m version](https://www.electrokit.com/dc-kabel-2.1/5.5mm-30cm-oppen-anda) is equally fine if in stock. |
| 5 | [Adapter cable USB-C to 5.5×2.1 mm DC plug, 5 V 3 A](https://www.electrokit.com/adapterkabel-usb-c-till-5.5x2.1mm-dc-plugg-5v-3a) | 2 | 2 × 55 SEK | Buck → Pi. Cut the DC plug off, screw the wires into the buck, shorten to about 10 cm, to the box layout (§2). Centre pin is +, so the wire to the centre is +. One spare. |
| 6 | [WAGO 221-413, 3-pole](https://www.electrokit.com/en/skarvdon-3-pos-0.2-4mm2-wago) | 6 | 6 × ~8 SEK | Split 12 V + and GND to panel and buck; spares. 0.2–4 mm², 32 A. |
| 7 | [WAGO 221-415, 5-pole](https://www.electrokit.com/en/skarvdon-5-pos-0.2-4mm2-wago) | 2 | 2 × 15 SEK | A common ground point. |
| 8 | [Inline fuse holder, MINI/ATM blade, 10 A, with leads](https://www.electrokit.com/mini-atm-flatsakringshallare-med-kabel-10a) | 2 | 2 × 29 SEK | First thing after the 12 V tap. 1.31 mm² leads, IP54, no fuse included. One spare. |
| 9 | [Flat cable IDC 40-pin for Raspberry Pi GPIO, 200 mm](https://www.electrokit.com/flatkabel-40p-for-raspberry-pi-gpio-200mm) | 1 | 28 SEK | Only needed if the HAT cannot sit on the Joy-it case (§2), but cheap enough to order now. **Both ends are female**, so it needs item 10 to take the HAT. **Not used (26 Nov):** its plug does not fit the Joy-it case's opening, so the HAT is on jumper wires (§2). |
| 10 | [Pin header 2.54 mm 2×20, male](https://www.electrokit.com/stiftlist-2.54mm-2x20p) | 1 | 15 SEK | Plugs into the ribbon's far end so the HAT's female header has pins to sit on. Check pin 1 before fitting the HAT (§8). **Not used (26 Nov)**, with item 9. |

About 900 SEK in all. 120 Ω resistors are not on the list: the ones from an Arduino kit are fine (§8).

WAGO lever connectors are fine for the bench and the MVP. For the competition car,
crimped and locking connectors are the better choice (vibration, `wiring.md` §4).

### Pick up locally (Kjell / Biltema)

| # | Item | Why |
| :--- | :--- | :--- |
| 11 | **MINI (ATM)** blade fuses, **3 A** (violet) | For the holder in item 8. Must be the MINI size. Electrokit also sells them ([3 A MINI](https://www.electrokit.com/flatsakring-3a-32vdc-mini-atm-violett), ~3 SEK) |
| 12 | Automotive wire, 0.75–1 mm², red and black | 12 V runs to the WAGOs |
| 13 | Heat shrink, cable ties | Securing and strain relief |

Already on hand: a 12 V bench supply and spare microSD cards (team room), 120 Ω resistors (Arduino kit).

### CAN connector (resolved 24 Nov)

| # | Item | Why | Before week 48? |
| :--- | :--- | :--- | :--- |
| 14 | Housings and crimp pins for the team's 2×3 CAN connector | Plugging into the car the way the other PCBs do | **Not needed (24 Nov):** the connector is Würth WR-MPC3, and housings plus male and female contacts are in ST Studio |

**Confirm the team has a crimp tool for WR-MPC3 / 3.0 mm contacts**; pliers or a generic
tool make crimps that fail under vibration. The pass-through board (§4.3) also needs two
PCB-mount WR-MPC3 headers.

### Pi box hardware (28 Nov)

The first Pi box holds its boards with **plain screws straight into printed posts**: the
screw cuts its own thread in the plastic, which holds well enough for boards that come out
only a few times. **Heat-set inserts are for the next version, not week 48:** the
perfboard becomes a PCB in a month or two and the box changes then anyway. Decided in the
mdust-cad repo, `projects/dashboard-pi-box/decisions.md`.

The list below is the detailed model's own hardware list (mdust-cad pull request #9, under
review on 28 Nov). It replaces the 27 Nov estimate: the pass-through board no longer takes
screws (a printed clamp holds it), and the clamp, the lid and the Pi now do. If the review
changes a length, this list follows the model.

| # | Item | Qty for one box | Why | Where |
| :--- | :--- | :--- | :--- | :--- |
| 15 | M2.5 screws, pan head, 10 mm | 6 | 4 for the CAN HAT's holes, 2 for the pass-through board's clamp, driven from outside through the cable wall. (Until 30 Nov the HAT took 8 mm.) | **Bought at Bauhaus 30 Nov** (Juan, 20). The Electrokit [M2.5×8](https://www.electrokit.com/skruv-ph-m2.5x8) and [M2.5×10](https://www.electrokit.com/skruv-ph-m2.5x10) ordered the same day are no longer needed. |
| 16 | M2 screws, pan head, 5 mm | 4 | The buck's 4 holes (they are too small for M2.5). (Until 30 Nov: 6 mm.) | **Bought at Bauhaus 30 Nov** (Juan, 10). The Electrokit [M2×6](https://www.electrokit.com/skruv-ph-m2x6) (art. 41013903) ordered the same day is no longer needed. |
| 17 | Brass heat-set inserts, M2.5 and M2 | A pack of each | Metal threads in the posts, for a box that is opened often. Fitted with a soldering iron; practise on a scrap print. Electrokit has [M2.5](https://www.electrokit.com/en/threaded-insert-m2.5-l-5.3mm-brass) (stock not checked; no M2 seen). Ask Mousa or the team first. Tell the CAD side which ones are bought: their length sets the hole depth. | **Not for week 48:** the next version. |
| 18 | M2.5 screws, countersunk (flat head): 10 mm and 14 mm | 4 × 10 mm, 2 × 14 mm | 10 mm: the lid's 4 screws (until 30 Nov: 8 mm). 14 mm: the Pi, 2 screws up through the box floor into the Joy-it case, in place of two of the case's own. **The Pi's must be 12.7 to 14.2 mm overall:** a 16 mm reaches 1.8 mm past where the case's own screws end, a 12 mm grips 2.2 mm less, and the model's build stops on either. An M2.5×16 countersunk cut down to 14 does: run a nut on first, cut, file the end, and unscrew the nut to clean the thread. | **Both bought at Bauhaus 30 Nov** (Juan, 20 of each). Before fitting the Pi, measure one 14 mm screw overall, head included: it must be 12.7 to 14.2 mm. The Electrokit [M2.5×8 countersunk](https://www.electrokit.com/skruv-ph-m2.5x8-forsankt) ordered the same day is no longer needed. The 14 mm is not at Electrokit (6, 8 and 10 mm only). Bauhaus has [Suki M2,5×14, pack of 20](https://www.bauhaus.se/maskinskruv-suki-m2-5x14mm-20st-frp) (art. 1434716, 29.95 kr), countersunk with a slotted head (DIN 963, per the same item on bauhaus.dk); pick the store on the page to see its stock. **Not the pack of 10 with the same name** (art. 1434723): by its EAN that one is a DIN 84 cheese head. To cut down: RS (Elfa Distrelec) has [M2.5×16 countersunk, DIN 965](https://se.rs-online.com/web/p/machine-screws/1795678), 100 for about 137 kr plus 119 kr shipping. Checked 29 Nov. |
| 19 | M2.5 washers | 2 | Under the clamp screws' heads. | **Bought at Bauhaus 30 Nov** (Juan, 20). The Electrokit [M2.5 washer](https://www.electrokit.com/bricka-m2.5) ordered the same day is no longer needed. |
| 20 | 4 mm wood screws for the box's 4 ears, with M4 flat washers | 4 screws, 4 washers | Hold the box to the wooden board Thea and Mousa mount it on: one screw through each ear into the wood, with a washer under its head (a countersunk head on its own wedges into the hole and can split the printed ear). The ears' holes are 4.5 mm since 30 Nov (3.4 mm for M3 before). Screw length: the 4 mm ear plus the washer plus what Thea wants in the wood. | **Thea's own screws** (she has 4 mm wood screws, 30 Nov). Ordinary M4 flat washers, 9 mm across (ISO 7089 / DIN 125), not large ones, which overhang the ear: check that Thea or the team room has them. The Electrokit [330-piece screw kit](https://www.electrokit.com/skruvsats-330-st) (art. 41023200) ordered 30 Nov for M3 ear screws is no longer needed for the ears. |
| 21 | Cable ties, at most 4 mm wide and 1.5 mm thick | 8 | Every tie slot in the box is sized for that: strain relief outside the cable wall, the USB-C lead on the floor, the jumper wires. The common 2.5 mm and 3.6 mm wide ties fit. | The team room, else Biltema (item 13) |
| 22 | Kapton tape | A roll | Holds each end's jumper housings together as one block, the spare jumper length to the bundle, and the optional C2 ground wire flat on the pass-through board. Not PVC electrical tape: its glue softens in a warm box and the tape creeps and unwinds. | **On hand** (Juan) |
| 23 | 3M VHB LSE-110WF double-sided foam tape | A 30 × 19 mm piece | Holds the WAGO to the box floor. Not a rubber-adhesive foam tape in its place: those soften in heat. | **On hand** (Juan) |

Electrokit sells these screws one at a time, with a minimum of 20 to 25 of each, at well
under 1 SEK apiece: items 15, 16, 18 (8 mm) and 19 come to about 70 SEK in one order, so
the spares come free. **Hornbach has none of the sizes inside the box:** its online range,
checked 28 and 29 Nov, has no M2 screw, one M2.5 screw (a 16 mm cheese head) and no
countersunk screw below M3. On 29 Nov Bauhaus had no M2×6 or M2.5×8, and its M2.5×10 is
a cheese head; Biltema's machine screws start at M4; Kjell & Company's screw kits have M2
and M2.5 only in 12 and 19 mm. On 30 Nov, in the store, Juan found M2×5 and M2.5×10 pan
head screws, M2.5 washers and M2.5×10 countersunk screws at Bauhaus, and the model was
changed to take those lengths.

### Not ordering

- **AliExpress:** typical delivery to Sweden is longer than the two weeks available.
- **USB-to-CAN adapters at Electrokit** (Waveshare USB-CAN-A, USB-CAN-FD-B): neither page
  confirms they work as a native Linux SocketCAN interface. A candleLight/gs_usb adapter
  would, and is a useful laptop sniffing tool later, but it is not needed for the MVP.
- **PiCAN3** (1 399 SEK): CAN plus a 6–24 V supply for the Pi on one board. Worth
  revisiting for the competition car; the HAT plus the buck do the same job for the MVP.

---

## 6 Open questions for the team room (Sat 14 Nov)

> **Answered 24 Nov:** 1–5 (cable, connector and pinout, see the status table and §4.4),
> 11–12 (12 V from the fuse box), 14 (panel labels match). Questions 10 and 17 are handled in the
> software work. **Still open:** 6 (crimp tool), 7–9 (chain ends, where the
> dashboard sits in the chain, bitrate), 13, 15–16.
>
> **Answered 26 Nov:** 15. The header sits down in an opening in the Joy-it heatsink, too
> narrow for the ribbon's plug, so the HAT is wired with jumper wires (§2).

**CAN cable**
1. The purple cable: how many cores, and which colours? Is it CANH + CANL only, or does
   it carry a ground or 12 V too?
2. Is it twisted pair? Is the shield foil, braid, or both, and where is the shield
   grounded on the other PCBs (one end only, or both)?
3. What is written on the cable jacket? (Part number, impedance, usually 120 Ω for CAN.)

**Connector**
4. Photograph the 2×3 connector, both halves. Brand and series markings (Molex, JST,
   TE…) are usually moulded on the side. Measure the pin pitch (3.0 mm = Micro-Fit,
   4.2 mm = Mini-Fit, 2.54 mm = generic).
5. What is the pinout on the other PCBs? Which pins are CANH, CANL, GND, and are any
   carrying 12 V?
6. Is there a crimp tool for it in the room, and spare housings and pins?

**The bus**
7. Where are the two physical ends of the CAN backbone, and where are the two 120 Ω
   terminators? Measure CANH–CANL with the LV off: ≈ 60 Ω is correct.
8. Where on the backbone will the dashboard connect? Is it an end?
9. Bitrate: confirm 500 kbit/s with the motor-controller and BMS owners.
10. Which CAN IDs are still missing (gear, blinker/hazard, pedal)? Who owns each, and can
    any of them be on the bus by week 48? Remember the kernel filter (`wiring.md` §2):
    a new ID outside `0x400`–`0x41F`, `0x500`–`0x51F` or extended `0x100`–`0x107` is
    invisible until the filter is widened.

**12 V source**
11. Where does the 12 V come from in the car today: a DC-DC off the pack, or an auxiliary
    battery? (For the MVP either works. For BWSC it must be from the pack, Reg. 2.25.2.)
12. How much current is available on it, and is there a free fused output or a
    connector to tap into?

**On the bench**
13. Is the micro-HDMI cable still there? Are both Riverdi panels there?
14. Read the part-number label on the back of each Riverdi panel and confirm it matches
    `display-hardware.md` (frameless, 7″ `RVT70HSHNWN00`, 5″ `RVT50HQHNWN00`). The 7″
    jack should be 5.5 × 2.1 mm.
15. Can a HAT plug on to the Pi with the Joy-it case closed, or is the header covered?
16. Is the ESP32 simulator in the room with a working transceiver (second node for
    §4.2 step 3)?

**Using the dashboard in the car**
17. How will someone switch between the driver screen and the debug screen in the car,
    with no keyboard? Options: a small USB keypad, a push button on a GPIO pin, or simply
    starting the Pi in a chosen mode. Decide before building the switch, because of the
    rule in §7.

---

## 7 Software for the MVP (after the hardware)

Hardware-first, so these start once the bench rig works, but stages 1–2 of `pi-setup.md`
need no hardware and can run in parallel.

### Must, by end of week 48

1. **Debug dashboard (new).** The car's only telemetry for now, so it has to show what is
   happening on the bus, not just pretty values. It replaces the current
   `DebugDashboard.qml`, which is unreadable and duplicates the alert logic (roadmap
   Known Issues). Contents:
   - every decoded value, with **its age** (time since the last frame), so a stale value
     is visible as stale;
   - per-source liveness: motor controller, BMS, and later lights, gear and pedal;
   - bus health: frames per second, error counters, bus state (`ERROR-ACTIVE` /
     `ERROR-PASSIVE` / `BUS-OFF`);
   - a short list of **recent raw frames by ID** (a small `candump` on screen), which is
     how missing IDs get found;
   - the values the race screen no longer shows but the backend still decodes (DSP
     board temperature, bus current, amp-hours, motor RPM). This turns the "dead
     plumbing" known issue into something useful.

   **The compliance rule still applies** (`CLAUDE.md` invariants, Reg. 2.25.1): speed,
   indicators, hazard and ESS warnings must stay visible while the car moves. So either
   the debug screen keeps a strip with those items, or it is only reachable when
   `backend.vehicleStopped`. For the MVP, the strip is the useful choice, because the
   point is debugging while driving.

2. **Real CAN tested.** Stage 2 (`vcan0`) now, then Stage 3 and 4 on the bench, then the
   car's bus in listen-only mode (§4.3).

3. **Starts by itself.** In the car there is no keyboard: the Pi must boot straight into
   the dashboard (`--kiosk`, autostart at boot). This is roadmap Stage 5 work, pulled
   forward because the MVP needs it.

4. **Remove leftover code that is not for BWSC.** The main candidate is **lap mode** (a
   circuit-racing feature: `L` key, lap delta, "LAP MODE" caption, `lapModeActive`,
   `targetDeltaTime`), already on the roadmap's Should list. A search finds no other
   iESC-specific code left after the refocus commit. **Done 3 Dec** (D27).

### Should, if time allows

- Read-only root filesystem, because the Pi loses power abruptly at every key-off.
  Until then, expect an occasional corrupted SD card and keep a pre-flashed spare microSD card.
- Measure the Pi + panel power draw on the 12 V side.

### Not for the MVP

BMS charge/discharge limits, ESS threshold values, panel choice for BWSC, enclosure and
mount design, read-only root. All stay on `roadmap.md`.

---

## 8 Bench checklist — the one place to follow

Every check from this plan, in the order you meet them. Tick them off as you go. A failed
check is fixed before moving on, because each later step depends on the earlier ones.

### Before anything is connected

- [ ] **Buck output.** Solder on the EKM006's two screw terminals, then set VSEL for 5 V
  with a solder bridge or jumper (open = 3.3 V, shorted = 5 V). Feed it 12 V from the
  bench supply with nothing on its output: multimeter reads **5.0–5.2 V**.
- [ ] **USB-C lead.** Cut the DC plug off the adapter cable, find + with continuity (the
  wire to the plug's centre pin), shorten it to the box layout's length (about 10 cm), put
  ferrules on and screw it into the buck. With 12 V on the buck, measure **5.0–5.2 V
  between VBUS and GND at the USB-C plug** (outer contacts of the plug are awkward;
  measuring at the buck end and checking continuity to the plug's shell for GND is
  enough).
- [ ] **Panel pigtail polarity.** On the DC pigtail, find which wire goes to the centre
  pin (continuity). Centre = **+12 V** (datasheet: pin 1 VDD). Mark it.
- [ ] **Fuse.** On the bench: 3 A MINI blade fuse in the inline holder, holder on the +
  lead, first thing after the 12 V source. In the car, the fuse box replaces the inline
  holder (status table).
- [ ] **120 Ω resistors** (only if building a bench bus). Measure one: anything from about
  114 to 126 Ω is fine. Ordinary ¼ W resistors are plenty: across a CAN bus they dissipate
  well under 0.1 W.

### Pi and panel on the bench supply

- [ ] Pi boots from the buck. Bench supply current noted: ______ A at 12 V.
- [ ] **Under-voltage.** With the dashboard running for a few minutes:
  `vcgencmd get_throttled` prints **`throttled=0x0`**.
- [ ] **Voltage at the Pi under load.** Multimeter on **GPIO pin 2 (5 V) and pin 6 (GND)**:
  **≥ 4.9 V**. If it is lower, shorten or thicken the USB-C lead.
- [ ] Riverdi panel on 12 V shows a picture. If not within an hour, swap to the AliExpress
  screen (§3).
- [ ] Panel resolution: the dashboard fills the screen with `--panel 7in` (or `5in`). If the
  7″ comes up at the wrong resolution, add `video=HDMI-A-1:1024x600M@60D` to
  `/boot/firmware/config.txt` (`display-hardware.md`).
- [ ] Total current with panel and Pi running: ______ A at 12 V (expect around 1–1.5 A).

### CAN HAT

- [ ] **Jumper wires** (§2): push the eight wires onto Pi pins 17–26, **without the HAT**.
  Power the Pi and measure at the free ends: **3.3 V on the pin 17 wire**, continuity to
  GND on the pin 20 and 25 wires, and no wire on 5 V. Only then push them onto the HAT,
  pin N to pin N. One pin over would put the wrong signal on every wire.
- [ ] Read the HAT's crystal: `12.000` → `oscillator=12000000`, `8.000` → `8000000`.
- [ ] `config.txt` overlay added (§4.1), reboot, `dmesg | grep -i mcp` shows
  `MCP2515 successfully initialized`.
- [ ] Loopback test passes (`pi-setup.md` Stage 3), and keeps passing while you shake the
  jumper wires. Do this before the box's fit test: the stacking-header fallback (§2)
  takes a few days to arrive.
- [ ] Case fans still spin with the HAT fitted (pins 4 and 6).

### On the car's bus

- [ ] Pass-through board (§4.4): PCB-mount male WR-MPC3 legs bent to the 2.54 mm holes and
  soldered, no glue (D22). Until the Pi box holds them, hold the connector's body when
  plugging in or out. No bent leg touching its neighbour.
- [ ] Pass-through board (§4.3): continuity CANH in ↔ CANH out ↔ HAT CAN_H, same for
  CANL and GND, and **no** continuity between CANH and CANL.
- [ ] Car LV off: **≈ 60 Ω across CANH–CANL**. The HAT's terminator DIP switch **off**
  unless the dashboard is a chain end.
- [ ] `listen-only on` first (§4.3), then `candump -ta can0` shows frames.
- [ ] Every ID seen written down (finds the missing gear / blinker / pedal IDs).
- [ ] Listen-only off; dashboard shows live values and a green CAN dot.

---

## 9 Timeline

| When | What |
| :--- | :--- |
| **Fri 13 Nov** | Place the Electrokit order (§5 items 1–5). |
| **Sat 14 Nov** | Team room: answer §6. Photograph the connector and cable. |
| Sun 15 Nov | Pick up Kjell/Biltema items (11–13) if stores are open; otherwise Monday. |
| **Mon 16 Nov** | Order connector housings/pins (item 14). Pi: finish Stage 1 and Stage 2 (`vcan0`). |
| Tue 17 – Wed 18 Nov | Electrokit order arrives. Bench: 12 V → buck → Pi, `vcgencmd get_throttled`. Riverdi panel on 12 V. HAT bring-up (§4.2). |
| Thu 19 – Sun 22 Nov (wk 47) | Debug dashboard. Kiosk autostart. Remove lap mode. Build the harness with the real connector. 3D-print the panel frame and bracket, and the Pi + HAT case. |
| Mon 23 – Wed 25 Nov (wk 48) | In the car: listen-only on the real bus, `candump`, then the dashboard. Note every ID seen. |
| Thu 26 – Sun 29 Nov (wk 48) | Fix what the real bus showed. Drive test. Buffer. Pi box: design done Fri 27 Nov, printed and fitted by Sun 29 Nov (Tue 1 Dec at the latest). |

---

## Appendix A — Testing the modified MCP2515 board (later, not on the MVP path)

The hand-modified board (TJA1050 removed, SN65HVD23x fitted) may have been overheated
while soldering. It is not needed for the MVP, but once the HAT works it is worth
testing: if it passes, it is a spare and a second bench node. Each step tests one more
part, so the first failure points at the fault.

**A. Look (unpowered).** Read the chip marking: SN65HVD230, 231 and 232 all work at
3.3 V and are pin-compatible with the TJA1050 (1 D/TXD, 2 GND, 3 VCC, 4 R/RXD, 5 Vref,
6 CANL, 7 CANH, 8 Rs). Look for lifted pins, bridges and a discoloured board. Read the
crystal (`8.000` / `16.000`).

**B. Measure (unpowered).** VCC to GND is not a short. CANH to CANL ≈ 120 Ω (onboard
terminator). **Pin 8 (Rs) to GND ≈ 0 Ω**: a high Rs puts the SN65HVD230 in standby, where
it receives but never transmits (the 232 has no Rs; skip this for it).

**C. Loopback.** Wire it as in §2 (VCC on **3.3 V**) and follow `pi-setup.md` Stage 3.
Proves SPI and the MCP2515, but not the transceiver.

**D. "Nobody answers" test, one node.** Normal mode, a second 120 Ω at the end of a short
lead, then `cansend can0 402#0000F04200002041` and `ip -details -statistics link show
can0`. A lone node gets no acknowledgement and keeps retrying:

| Result | Meaning |
| :--- | :--- |
| `ERROR-PASSIVE`, `berr-counter tx 128`, stays there | Transceiver works: the only error is the missing acknowledgement, which stops counting at 128 |
| `BUS-OFF` | It reads its own bits back wrong: transceiver path broken or CANH/CANL shorted |
| `ERROR-ACTIVE`, counters 0, nothing sent | The frame never left: check Rs, transceiver VCC, the TXD pad |

**E. Two nodes.** With the HAT as `can0` on the same Pi, wire the old module by jumper
wires as `can1`: its CS to **pin 26 (CE1)**, INT to **pin 18 (GPIO24)**, sharing power,
ground and the three SPI lines, plus
`dtoverlay=mcp2515-can1,oscillator=<its crystal>,interrupt=24`. Join CANH–CANH and
CANL–CANL (≈ 60 Ω across them unpowered), then `candump` on one and `cansend` on the
other, both ways.

---

## Where the truth lives

- **Pin assignments, overlay values, filter ranges:** `wiring.md` §2. Update it when the
  board in the car or a pin changes.
- **Step-by-step Pi and CAN bring-up:** `pi-setup.md`.
- **Panels:** `display-hardware.md` and Riverdi's datasheet for the exact part number.
- **Competition requirements for the installation:** `wiring.md` §3.
- **Prices and stock** above were read from Electrokit's product pages on 13 Nov 2026 and
  will drift. Check before ordering.
