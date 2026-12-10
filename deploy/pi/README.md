# deploy/pi — making the Pi the car's screen

Scripts and systemd services that boot the Raspberry Pi straight into the dashboard,
show nothing of the operating system, restart the app if it crashes, and make the SD card
read-only so power cuts cannot corrupt it.

**Read `docs/hardware/in-car-boot.md` first**; §9 is the step-by-step.

| File | Installed to | Purpose |
| :-- | :-- | :-- |
| `setup-pi.sh` | — (run once with sudo) | Installs everything below, hides boot output, boots without the desktop |
| `install-dashboard.sh` | — (run after each update) | Builds a release binary into `/opt/solar-dashboard/` and restarts the service |
| `check-pi.sh` | — (run any time) | Checks every setting and prints `ok` / `WARN` / `FAIL`. Changes nothing |
| `dashboard-readonly` | `/usr/local/sbin/` | `on`, `off`, `status` for the read-only card |
| `start-dashboard` | `/usr/local/lib/solar-dashboard/` | Waits for `can0`, sets up EGLFS, runs the app |
| `can-up` | `/usr/local/lib/solar-dashboard/` | Bitrate, listen-only, bus-off recovery for `can0` |
| `systemd/*.service` | `/etc/systemd/system/` | `solar-dashboard` and `solar-can` |
| `conf/dashboard.env` | `/etc/solar-dashboard/` | The settings. Not overwritten if it already exists |
| `conf/journald.conf` | `/etc/systemd/journald.conf.d/` | Logs in RAM only |
| `conf/watchdog.conf` | `/etc/systemd/system.conf.d/` | Hardware watchdog resets a hung Pi |
