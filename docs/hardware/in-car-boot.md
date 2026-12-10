# In-car boot: from power-on to the dashboard, and surviving power loss

This is **Stage 5** of `pi-setup.md` (roadmap: "Kiosk autostart at boot" and "Read-only
root filesystem"). It turns the bench Pi into the car's screen:

1. The Pi switches on by itself when the car's 12 V comes on.
2. It boots straight into the dashboard, full screen, with the existing `--kiosk` flag.
3. It never shows anything of the operating system: no rainbow square, no Raspberry Pi
   logo, no scrolling text, no login prompt, no desktop, no mouse cursor.
4. If the dashboard crashes it is back within about two seconds. If the whole Pi hangs, a
   hardware watchdog resets it.
5. Cutting the power at any moment, which safe state does every time (Reg. 2.28.1,
   `../regulatory-compliance.md` §3), cannot corrupt the SD card.

The scripts that do all of this are in **`deploy/pi/`**. Everything below explains what
they do and why, and how to check each part on the bench before it goes in the car.

> **Status (10 Dec 2026): written, not yet run on the Pi.** The scripts pass a shell
> syntax check and `shellcheck`, but nobody has booted a Pi with them yet. Do the first
> run on the bench, with a keyboard and SSH to hand, following §9.
> **`deploy/pi/check-pi.sh` checks every setting in this document on the Pi** and prints
> `ok`, `WARN` or `FAIL` for each (§9a). Run it after any change and before every drive.

---

## 1 What we have, and what that means here

| Part | What we have | What it means for this stage |
| :-- | :-- | :-- |
| Computer | Raspberry Pi 4 Model B, 2 GB, in the Joy-it case with two fans | Boots on its own when 5 V appears (§2). 2 GB is plenty for a RAM layer over a read-only card (§6) |
| OS | Raspberry Pi OS **Trixie**, 64-bit, with desktop; Qt 6.8.2 (`pi-setup.md`) | We keep this install and switch the desktop off, rather than reflashing Lite (§3) |
| Power | 12 V from fuse slot 2 → **Electrokit EKM006** buck, 5 V → USB-C (D01, D02) | The Pi gets power exactly when the car's LV bus is on. No button, no ignition wire needed |
| CAN | **Waveshare RS485 CAN HAT** (MCP2515, normally a 12 MHz crystal), on jumper wires, `can0` | The dashboard must not start before `can0` exists, or it falls back to the simulator (§5) |
| Panel | Riverdi 7″ 1024×600 on HDMI for the MVP; 5″ 800×480 still a candidate | Both powered from the same 12 V at the same moment, so the HDMI output is forced on (§4) |
| SD card | A spare from the team room. **Make and model not recorded anywhere** | Fine for now once it is read-only; buy proper cards for the race (§7) |

The rule that already decides the power-loss question is in `wiring.md` §4: *"Abrupt
power loss: tolerated by software (read-only root), not by hold-up hardware."* This
stage is that software.

---

## 2 Power on: nothing to do

A Raspberry Pi 4 has no power button. It starts booting the instant 5 V arrives on
USB-C, and the buck is fed from the fuse box, which is live whenever the car's LV bus is
on. So **"power on with the car" is already true**: no ignition-sense wire, no relay.

One trap: **never shut the Pi down from software while the car is on** (`sudo shutdown`,
`poweroff`, `halt`). A halted Pi with power still applied stays dark until the power is
cut and restored. In the car, that means the driver has no screen until the next safe
state. Use `sudo reboot` instead, which comes back on its own. With the read-only card
(§6) there is never a reason to shut down cleanly: pulling the power is the normal way to
switch it off.

---

## 3 Boot straight into the dashboard

**What changes:** the Pi stops starting the desktop. Instead, a **systemd service** (a
program that Linux starts at boot and looks after) runs `SolarDashboard --kiosk`, and Qt
draws directly on the display through its **EGLFS** backend, with no desktop underneath.

Why not keep the desktop and auto-start the app in it:

- The desktop shows itself for several seconds before the app covers it: wallpaper,
  taskbar, maybe a "low voltage" or update popup.
- It is a second large program that can crash, hang, or put a dialog over the dashboard.
- It costs boot time, and boot time matters (§8).

With EGLFS the app owns the whole screen, and there is nothing else to show. The desktop
stays installed, so it is still there for development (§10).

The pieces, all installed by `deploy/pi/setup-pi.sh`:

| File on the Pi | From | What it does |
| :-- | :-- | :-- |
| `/etc/systemd/system/solar-dashboard.service` | `deploy/pi/systemd/` | Starts the dashboard at boot as user `dashboard`, restarts it 1 s after any exit, forever |
| `/usr/local/lib/solar-dashboard/start-dashboard` | `deploy/pi/` | Waits for `can0` (§5), sets up EGLFS, then runs the app with `DASHBOARD_ARGS` |
| `/etc/systemd/system/solar-can.service` | `deploy/pi/systemd/` | Brings `can0` up at 500 kbit/s, **listen-only**, as soon as the HAT's chip is found |
| `/usr/local/lib/solar-dashboard/can-up` | `deploy/pi/` | The `ip link` commands from `pi-setup.md` Stage 3, plus automatic bus-off recovery |
| `/etc/solar-dashboard/dashboard.env` | `deploy/pi/conf/` | **The settings:** bitrate, listen-only, the app's flags. Edit here, not in the service |
| `deploy/pi/check-pi.sh` | run from the repo | Checks every setting below and prints `ok` / `WARN` / `FAIL` (§9a) |
| `/opt/solar-dashboard/SolarDashboard` | built by `install-dashboard.sh` | The binary the car runs. Kept apart from your `build/` folder, so a half-finished build is never what boots |

**Listen-only** (`CAN_LISTEN_ONLY=on`): the CAN controller then never puts a single bit on
the bus, not even the acknowledge bit or an error frame. The dashboard only listens
anyway, so this costs nothing and means a fault on our side cannot disturb the car's bus.
It does need some other node to acknowledge frames, which the car always has. On a
two-node bench where the Pi is the only receiver, set it to `off`.

**The app's flags:** `--kiosk --can-interface can0`. `can0` is also the default; it is written out so the flags say everything. `--panel` is not needed: on EGLFS the window is always
the whole screen, and the UI scales itself to it (800×480 reference). For a demo with no
CAN hardware, set `DASHBOARD_ARGS="--kiosk --simulate"`.

---

## 4 Never show the operating system

Everything a Pi normally puts on screen, and what hides it:

| What would show | When | Hidden by |
| :-- | :-- | :-- |
| Rainbow square | First second of power | `disable_splash=1` in `config.txt` |
| Raspberry Pi logos (one per CPU core) | Kernel start | `logo.nologo` in `cmdline.txt` |
| Scrolling boot text | Kernel and systemd start | `console=tty3` (text goes to a screen nobody looks at), `quiet loglevel=3`, `systemd.show_status=false` |
| Raspberry Pi splash picture (Plymouth) | During boot | `splash` removed and `plymouth.enable=0` in `cmdline.txt`. Switched off, not just hidden: Plymouth would otherwise hold the display while the dashboard tries to take it, and the dashboard would fail and retry until it let go |
| Blinking text cursor | Before the app starts | `vt.global_cursor_default=0` |
| Login prompt | After boot | `getty@tty1` disabled; the dashboard service owns that screen |
| Desktop, taskbar, popups | After boot | Desktop not started (`multi-user.target`) |
| Mouse cursor | While running | `QT_QPA_EGLFS_HIDECURSOR=1`, and `--kiosk` already blanks it |
| Screen blanking after 10 min | While running | `consoleblank=0` |

So the panel stays **black from power-on until the dashboard's first frame.** A team-logo
boot picture could fill that gap later (a Plymouth theme); it is cosmetic and left out.

**HDMI forced on.** The Pi checks for a monitor once, at boot. The panel and the Pi come on
from the same 12 V at the same moment, so the panel may not be awake yet when the Pi
looks, and then the Pi switches HDMI off for good. `video=HDMI-A-1:1024x600@60D` in
`cmdline.txt` (the `D` means "on, whatever you detect") prevents that. `setup-pi.sh
--panel 5in` writes `800x480` instead.

`setup-pi.sh` keeps a copy of both files as `config.txt.before-dashboard` and
`cmdline.txt.before-dashboard` in `/boot/firmware/`, so any of this can be undone by
copying them back, even from a Windows PC with the card in a reader.

---

## 5 When something fails while driving

| Failure | What happens | How |
| :-- | :-- | :-- |
| Dashboard crashes or quits (`Esc` on a keyboard) | Back on screen in about 2 s | `Restart=always`, `RestartSec=1`, and no limit on how many times |
| Whole Pi hangs (kernel, systemd) | Pi resets itself, dashboard back in a normal boot time | Hardware watchdog, `RuntimeWatchdogSec=10s`; `panic=5` for a kernel crash |
| CAN bus-off (cable pulled and replugged) | Controller recovers after 100 ms on its own | `restart-ms 100` in `can-up` |
| CAN HAT never found (jumper wire off, overlay wrong) | **Screen stays black;** the log says why | `start-dashboard` refuses to run without `can0` |
| Pi under-voltage (buck sagging) | Pi throttles, may corrupt writes | Check `vcgencmd get_throttled` on the bench (§9); with a read-only card nothing is being written |

**Why black, and not the dashboard, when there is no `can0`.** Today, if `SolarDashboard`
cannot open `can0` it **falls back to the simulator** (`main.cpp`, "falls back to the
simulator with a warning"). On a desk that is convenient; in the car it would put a
moving, believable speed and power on the driver's screen from a car that has none,
which is exactly the failure this project is designed against (`CLAUDE.md`, "absent data
is never rendered as a plausible number"). So the launcher waits up to 30 s for `can0`
and otherwise exits without starting the app; systemd tries again every second, so a HAT
that appears late is still picked up.

**The proper fix is in the app (not done here):** with `--kiosk` (or a new flag), never
fall back to the simulator. Show `--` and a red CAN dot, and keep retrying `can0`. Then the
launcher's wait can go, and a missing HAT shows an honest dashboard instead of a black
screen. Left for the dashboard code, which another session is changing right now.

If `can0` exists but is **down** (bring-up failed), the app starts anyway: it opens a down
interface without complaint and shows `--` with a red CAN dot, which is the truth.

---

## 6 Power loss: make the card read-only

**Why cards break.** Linux keeps recent changes to files in memory and writes them to the
card a little later. Cut the power in between and a file, or the filesystem's own
bookkeeping, is half-written. Most of the time the next boot repairs it. Do that hundreds
of times (every safe state, every time the car is switched off) and eventually one
power cut lands on something the Pi needs to boot. The card itself can also be mid-way
through moving data around internally when the power goes.

**The fix: never write to the card at all.** Raspberry Pi OS has this built in, as the
**overlay file system**: the card is mounted read-only, and a layer in RAM sits on top of
it. Programs can still write files; the writes go to RAM and simply disappear at
power-off. The card underneath never changes, so there is nothing to corrupt. The boot
partition is made read-only too.

The boot partition matters on its own. It is a FAT partition, and Linux marks a FAT
partition "in use" **on the card** every time it mounts it writable, then clears the mark
at a clean shutdown. So a writable boot partition is written at every boot even if
nothing else changes, and every power cut leaves it marked. `dashboard-readonly on` adds
`ro` for `/boot/firmware` to `/etc/fstab`, and it stays read-only even when the root is
made writable again for an update. The scripts that need to write there (`setup-pi.sh`,
`dashboard-readonly`) open it themselves; for anything else, such as a kernel update with
`apt full-upgrade`, run `sudo mount -o remount,rw /boot/firmware` first.

`overlayroot`, the package behind the read-only mode, is installed by `setup-pi.sh` up
front, so switching read-only on never needs internet (the car has none).

```bash
sudo dashboard-readonly on      # takes effect at the next boot
sudo reboot
dashboard-readonly status       # "read-only (overlay)"
```

What it costs:

- **Every change is lost at power-off**: settings, installed packages, a new dashboard
  build. To change anything, switch it off first (§10). That is the point, but it catches
  everyone once.
- **Logs are in RAM only.** `journalctl -u solar-dashboard -b` works until the power is
  cut. `setup-pi.sh` already sets the journal to RAM (`Storage=volatile`, 32 MB cap).
  If we later want logs that survive a crash on the road, add a small separate writable
  partition or a USB stick for them only; not needed now.
- **RAM use:** the RAM layer only holds what is written while running, a few MB. The
  dashboard writes nothing (no settings, no files: checked in the code, 10 Dec).
- **The clock resets at every boot.** The Pi has no clock battery; it normally saves the
  time at shutdown, which a read-only card cannot keep. Until it finds Wi-Fi, log times
  are wrong. The dashboard shows no clock, so the driver never sees it.

`setup-pi.sh` also turns off what writes to the card or slows the boot for no use in the
car: the swap file, the daily `apt` and `man-db` timers, automatic updates, waiting for
Wi-Fi at boot, Bluetooth, the modem and printer services, the EEPROM update check, and
cloud-init (it only applies Raspberry Pi Imager's settings on the first boot). **Wi-Fi,
SSH and `solarpi.local` stay on**, for the pits.

Settings that keep a power cut harmless, all checked by `check-pi.sh`:

| Setting | Where | Why |
| :-- | :-- | :-- |
| Root read-only, RAM layer on top | `dashboard-readonly on` (overlayroot) | Nothing on the card can be half-written |
| Boot partition read-only | `/etc/fstab` | Not even the FAT "in use" mark is written |
| Journal in RAM | `journald.conf.d/50-solar-dashboard.conf` | Logs never write to the card |
| No swap file | `dphys-swapfile` off | Swap would write to the card constantly |
| No automatic updates | apt timers, `unattended-upgrades` off | An update half-done at a power cut is the classic way to brick a Pi |
| Hardware watchdog, 10 s | `system.conf.d/50-solar-watchdog.conf` | A hung Pi resets itself |
| `panic=5` | `cmdline.txt` | A kernel crash reboots instead of freezing |
| Stable 5 V | EKM006 buck (D01) | Under-voltage is what corrupts writes; `check-pi.sh` reads `vcgencmd get_throttled` |

**Hold-up hardware (supercapacitor or UPS HAT plus a shutdown signal): not now.** With a
read-only card a clean shutdown protects nothing, so it would add parts, wiring and a
declaration under Reg. 2.5.11 for no gain. Reconsider only if the dashboard ever has to
*save* something while driving (lap logs, settings); then look at a small 5 V hold-up and
a GPIO "power failing" line, as `../reference/BWSC2027_Regulations_Reference.md` §6
describes. This matches `wiring.md` §4.

---

## 7 The SD card

**Can we keep the one we have?** Yes, for the MVP and bench, **once it is read-only.** A
read-only card is only ever read, and reading does not wear a card out or corrupt it on
power loss. The card's make and model are not written down anywhere, though: **read the
label and add it to this section.** It should be a known brand (SanDisk, Samsung,
Kingston), 16 GB or more, marked **A1** or **A2**. Unbranded or fake cards fail in strange
ways and are not worth debugging.

**For the race, buy better cards.** Read-only takes away almost all of the risk; a better
card covers the rest (a card that fails in the heat, or does internal housekeeping when
power goes):

| Kind | Examples | Why |
| :-- | :-- | :-- |
| **Industrial** (best) | Kingston Industrial, Swissbit, ATP, Delkin industrial; look for **pSLC** and **power-loss protection** | Rated −25/−40 to 85 °C, built to survive power cuts. Costs more, but you need only three |
| **High endurance** (good enough) | SanDisk High Endurance or Max Endurance, Samsung PRO Endurance | Made for dash cams: constant power cuts and heat. Cheap and easy to find |

Buy **three of the same card**: one in the car, one in the spare Pi (roadmap "Spares",
Reg. 3.15.2), one in the toolbox, all written from the same image (§10). A small card
(16–32 GB) is fine and quicker to copy.

Keep the card from walking out of its slot over 3000 km: the Pi 4's slot holds it by
friction only. A strip of Kapton tape across the card and slot edge is enough. The
box keeps the card reachable with fingers (box brief, requirement 2).

---

## 8 Boot time

After every safe state the Pi boots from cold, and the speed and indicators must be on
screen before the car can move (`../regulatory-compliance.md` §3).

### Where the time goes

A Pi 4 boots in stages, and only some of them can be shortened:

| Stage | Stock Pi OS with desktop | With this PR | Can we cut it? |
| :-- | :-- | :-- | :-- |
| Bootloader in the Pi's EEPROM, then firmware (`start4.elf`) reading `config.txt` | 3–5 s | 2.5–4 s | A little: no camera/display probing, no Bluetooth (done); EEPROM settings below |
| Linux kernel and initramfs | 2–4 s | 2–4 s | Hardly. The initramfs is needed for the read-only card and costs about 1 s |
| systemd: drivers, file systems, services | 8–15 s | 3–5 s | Yes: the dashboard no longer waits for the desktop, and slow services are off |
| Desktop, then the app started by hand or from autostart | 8–15 s | none | Gone |
| Qt starts and draws the first frame | 1–3 s | 1–2 s | Already fast: the QML is compiled into the binary |
| **Power to dashboard on screen** | **25–40 s** | **about 10–15 s** | |

These are **estimates** from what a Pi 4 usually does, not measurements of ours. Measure
before and after; the stopwatch number is the one that counts.

The services left running (Wi-Fi, SSH) do not delay the dashboard: systemd starts them
at the same time, and the dashboard waits only for the file systems and `can0`.

### How to measure

1. **Stopwatch:** from switching the 12 V on to the first dashboard frame. Do it five
   times and write down the slowest.
2. **`check-pi.sh`** prints "dashboard started N s after the kernel". Add 3–4 s of
   firmware for the total.
3. **Detail**, if something is slow:
   ```bash
   systemd-analyze                                      # firmware, kernel, userspace
   systemd-analyze critical-chain solar-dashboard.service
   systemd-analyze blame | head -20
   systemd-analyze plot > boot.svg                      # open on the PC
   ```

Write the number here and in the Electrical System Specification. Then compare it with
the car's own power-up: how long from leaving safe state until the car can actually drive
(VCU start-up, contactors, motor controller ready). The dashboard must win that race. If
the car can be ready sooner, raise it with the VCU owner.

### Faster still, if it needs to be

In order of effort:

1. **EEPROM settings** (a few hundred ms to about 1 s). Stored in the Pi itself, not on
   the card, so a spare Pi needs the same change:
   ```bash
   sudo rpi-eeprom-config --edit
   # set or add:
   BOOT_ORDER=0xf41     # SD first (the default; check nobody changed it)
   DISABLE_HDMI=1       # no bootloader diagnostics picture on the panel
   ```
   `DISABLE_HDMI=1` also means that if the Pi ever cannot boot, it shows nothing instead
   of its diagnostics screen. That is in line with "never show the OS", but debugging a
   dead Pi then needs a different Pi or the setting undone.
2. **`systemd-analyze blame`** and switch off anything slow that is still there.
3. **A purpose-built Linux image** (Buildroot or Yocto: only the kernel, Qt and the
   dashboard) boots a Pi 4 in roughly 5–7 s. That is weeks of work and a new thing to
   maintain. Not worth it unless the car's own power-up is faster than about 15 s.

What would *not* help: a faster SD card (boot reads only a few tens of MB) or
overclocking (risky in the heat, small gain).

---

## 9 Step by step, on the bench

Do this with the Pi on the bench, keyboard attached and SSH working. Stages 1 to 3 of
`pi-setup.md` must already pass (the dashboard builds, and `can0` comes up with the HAT).

1. **Get the code on the Pi** and up to date: `cd ~/dashboard && git pull`.
2. **Check the CAN overlay** is in `/boot/firmware/config.txt`, with the crystal read off
   the HAT (normally 12 MHz):
   `dtoverlay=mcp2515-can0,oscillator=12000000,interrupt=25,spimaxfrequency=2000000`
3. **Try EGLFS by hand first**, because it is the part most likely to need a tweak:
   ```bash
   sudo systemctl isolate multi-user.target    # stops the desktop for this boot only
   QT_QPA_PLATFORM=eglfs ./build/SolarDashboard --kiosk --simulate
   ```
   The dashboard should fill the panel. `Esc` quits. If Qt says it cannot find the
   `eglfs` plugin, run `sudo apt install qt6-qpa-plugins`. Any other error: §11.
4. **Run the setup:** `sudo ./deploy/pi/setup-pi.sh --panel 7in` (or `5in`). Read the
   warnings it prints.
5. **Install the dashboard:** `./deploy/pi/install-dashboard.sh`. It builds a release
   binary and copies it to `/opt/solar-dashboard/`.
6. **Reboot** and watch the panel: black, then the dashboard. Nothing else.
7. **Test it** (write the results in the roadmap):

   | Test | How | Pass |
   | :-- | :-- | :-- |
   | Boot to dashboard | Switch the bench 12 V on, stopwatch running | Dashboard, nothing else on screen; time written down (§8) |
   | Crash | `sudo pkill -9 SolarDashboard` over SSH | Back within about 2 s |
   | Panel late | Power the panel 10 s after the Pi | Picture appears when the panel wakes |
   | No HAT | Unplug the HAT's jumper block, reboot | Black screen, no fake numbers; `journalctl -u solar-dashboard` says why |
   | Live CAN | Loop the `0x402` frame from `pi-setup.md` Stage 2 from a second node. On a two-node bench set `CAN_LISTEN_ONLY=off` first: in listen-only nobody acknowledges the frames | 120 V shown, dots green |
   | Settings | `./deploy/pi/check-pi.sh` | No `FAIL` (one `WARN` for "root filesystem WRITABLE" is expected until step 8) |
   | Power supply | `vcgencmd get_throttled` after 10 min running | `throttled=0x0` |

8. **Make it read-only:** `sudo dashboard-readonly on && sudo reboot`, then
   `./deploy/pi/check-pi.sh`: no `FAIL` and no `WARN`.
9. **Power-cut test:** cut the 12 V at random moments, **at least 50 times**, including
   during boot and a few seconds after the dashboard appears. Every boot must reach the
   dashboard. This is the test that matters most.
10. **Soak test** (roadmap Stage 5): a full day running in the closed box, checking
    `vcgencmd measure_temp` and `vcgencmd get_throttled`, and memory with `free -m`.
11. **Make the spare cards** (§10).

### 9a What `check-pi.sh` checks

Every setting this document relies on, so nobody has to remember them:

- **Boot files:** `cmdline.txt` is one line with every token from §4, no `splash`,
  console not on the panel, HDMI forced on, `panic=5`; `config.txt` has the splash off,
  SPI on and the mcp2515 overlay.
- **Start-up:** boots without the desktop, no login prompt on the panel, both services
  enabled, the dashboard binary installed (and which version), the Qt EGLFS plugin
  present, the flags include `--kiosk` and **not** `--simulate`.
- **Power loss:** watchdog on, journal in RAM, no swap file, `overlayroot` installed,
  root and boot partition read-only.
- **Running now:** the dashboard is running (with its actual command line), how many
  times it has restarted since boot, how long after the kernel it started; `can0` up,
  listen-only, 500 kbit/s, error-active; no under-voltage or overheating since boot.

It changes nothing, so it is safe to run any time, including in the car.

### 9b Anything else that must be true every boot

Not settings the scripts can make, but things that will stop the screen working:

- **The crystal value in the mcp2515 overlay matches the HAT.** Wrong value: no error,
  just a dead bus (`pi-setup.md` Stage 3).
- **The HAT's jumper block is seated and tied.** It is the one connection inside the box
  that can work loose (box brief, requirement 6).
- **The panel mounting.** If it ends up upside down, set `QT_QPA_EGLFS_ROTATION=180` in
  `dashboard.env` instead of turning anything in the dashboard code.
- **Wi-Fi country.** Imager set it to Sweden (`cfg80211.ieee80211_regdom=SE` in
  `cmdline.txt`). In Australia it should be `AU`
  (`sudo raspi-config nonint do_wifi_country AU`, with the card writable). Only matters
  for SSH in the pits.
- **Card held in its slot** with tape (§7), and the image of the finished card kept
  (§10).
- **The app should never fall back to the simulator in the car** (§5). Until that is
  fixed in the code, the launcher's wait for `can0` is the guard.

---

## 10 Living with it

**Update the dashboard on the car:**

```bash
sudo dashboard-readonly off && sudo reboot
# after it is back:
cd ~/dashboard && git pull && ./deploy/pi/install-dashboard.sh
sudo dashboard-readonly on && sudo reboot
# after it is back:
./deploy/pi/check-pi.sh
```

Never leave it writable in the car. `check-pi.sh` (or `dashboard-readonly status`) says
which it is.

**Update the operating system** (rarely, and never the week before an event): writable
mode as above, then `sudo mount -o remount,rw /boot/firmware`, `sudo apt update && sudo apt
full-upgrade`, reboot, rerun `sudo ./deploy/pi/setup-pi.sh`, then read-only again. A
kernel update needs the boot partition, and the rerun puts back any boot setting an
update changed.

**Change a setting** (bitrate, listen-only, flags): the same, editing
`/etc/solar-dashboard/dashboard.env` in the middle, then
`sudo systemctl restart solar-dashboard`.

**See what it is doing:** `systemctl status solar-dashboard`,
`journalctl -u solar-dashboard -b`, `journalctl -u solar-can -b`,
`cat /opt/solar-dashboard/VERSION` (the git commit that is installed).

**Use the desktop again for development** (writable mode first):
`sudo systemctl disable solar-dashboard && sudo systemctl set-default graphical.target &&
sudo reboot`. Reverse with `enable` and `multi-user.target`.

**Image the finished card** for the spares: with the card read-only and tested, put it in
the Windows PC and read it to an `.img` file (Win32 Disk Imager's "Read", or `dd` on
Linux), then write that image to each spare card with Raspberry Pi Imager ("Use custom").
Keep the image file in the team's subsystem storage with the date and the `VERSION`.

---

## 11 Troubleshooting

**Black screen after boot.** SSH in and run `journalctl -u solar-dashboard -b`.
- `can0 did not appear`: the HAT is not found. `dmesg | grep -i mcp`; check the overlay
  line and the jumper wires (`pi-setup.md` Stage 3).
- `No dashboard at /opt/solar-dashboard/SolarDashboard`: run `install-dashboard.sh`.
- `Could not find DRM device` / `Could not set DRM master`: something else holds the
  display. Check the desktop really is off: `systemctl get-default` must say
  `multi-user.target`.
- `Failed to load platform plugin "eglfs"`: `sudo apt install qt6-qpa-plugins`.

**The dashboard comes up at the wrong size.** The forced `video=` mode in
`/boot/firmware/cmdline.txt` does not match the panel. Rerun `setup-pi.sh --panel …`.

**Boot text or a login prompt still shows.** Compare `/boot/firmware/cmdline.txt` with
§4; it must stay **one single line**.

**Nothing at all on the panel, not even during boot.** Undo everything from a PC: put the
card in a reader and copy `config.txt.before-dashboard` and `cmdline.txt.before-dashboard`
back over `config.txt` and `cmdline.txt` on the boot partition.

**Last resort, EGLFS will not work:** keep the desktop (`graphical.target`), and add
`SolarDashboard --kiosk` to the desktop's autostart. It works, but the desktop shows for a
few seconds at every boot; use it only to unblock a test day.
