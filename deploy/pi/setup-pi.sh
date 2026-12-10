#!/bin/bash
# One-time setup that turns a Raspberry Pi OS (Trixie) install into the in-car
# dashboard: boots with no desktop, no splash, no console text, no login prompt,
# and starts SolarDashboard on the display, restarting it if it ever exits.
#
#   sudo ./deploy/pi/setup-pi.sh [--panel 7in|5in]
#
# Safe to run again. It does NOT turn on the read-only root: do that last, with
# `sudo dashboard-readonly on`, once the dashboard is installed and works.
# Walk-through and the reasons for each step: docs/hardware/in-car-boot.md.
set -euo pipefail

PANEL=7in
while [ $# -gt 0 ]; do
    case "$1" in
        --panel) PANEL="${2:-}"; shift 2 ;;
        *) echo "Unknown argument: $1" >&2; exit 2 ;;
    esac
done
case "$PANEL" in
    7in) MODE=1024x600 ;;
    5in) MODE=800x480 ;;
    *) echo "--panel must be 7in or 5in" >&2; exit 2 ;;
esac

[ "$(id -u)" -eq 0 ] || { echo "Run with sudo." >&2; exit 1; }
if [ "$(findmnt -n -o FSTYPE /)" = overlay ]; then
    echo "The read-only root is on, so nothing written now would survive a reboot." >&2
    echo "Run: sudo dashboard-readonly off   (then reboot and run this again)" >&2
    exit 1
fi

HERE="$(cd "$(dirname "$0")" && pwd)"
BOOT=/boot/firmware
CONFIG="$BOOT/config.txt"
CMDLINE="$BOOT/cmdline.txt"
LIB=/usr/local/lib/solar-dashboard

step() { printf '\n== %s\n' "$*"; }

step "Packages"
# qt6-qpa-plugins holds the EGLFS backend that draws without a desktop.
apt-get install -y --no-install-recommends qt6-qpa-plugins can-utils

step "User 'dashboard' (runs the app; cannot log in)"
if ! id dashboard >/dev/null 2>&1; then
    useradd --system --no-create-home --shell /usr/sbin/nologin dashboard
fi
usermod -a -G video,render,input,tty dashboard

step "Scripts, services and settings"
install -d "$LIB" /etc/solar-dashboard /opt/solar-dashboard \
    /etc/systemd/journald.conf.d /etc/systemd/system.conf.d
install -m 0755 "$HERE/can-up" "$HERE/start-dashboard" "$LIB/"
install -m 0755 "$HERE/dashboard-readonly" /usr/local/sbin/dashboard-readonly
install -m 0644 "$HERE/systemd/solar-can.service" "$HERE/systemd/solar-dashboard.service" \
    /etc/systemd/system/
install -m 0644 "$HERE/conf/journald.conf" /etc/systemd/journald.conf.d/50-solar-dashboard.conf
install -m 0644 "$HERE/conf/watchdog.conf" /etc/systemd/system.conf.d/50-solar-watchdog.conf
# Never overwrite settings someone has already edited on this Pi.
if [ ! -f /etc/solar-dashboard/dashboard.env ]; then
    install -m 0644 "$HERE/conf/dashboard.env" /etc/solar-dashboard/dashboard.env
else
    echo "Keeping the existing /etc/solar-dashboard/dashboard.env"
fi

step "Boot configuration ($CONFIG)"
cp -n "$CONFIG" "$CONFIG.before-dashboard" || true
MARK_BEGIN="# >>> solar-dashboard >>>"
MARK_END="# <<< solar-dashboard <<<"
# Replace our block if it is there, so re-running does not pile up copies.
sed -i "/^$MARK_BEGIN\$/,/^$MARK_END\$/d" "$CONFIG"
cat >> "$CONFIG" <<CFG
$MARK_BEGIN
[all]
# No rainbow square at power-on.
disable_splash=1
# No extra wait before the kernel loads.
boot_delay=0
# SPI for the CAN HAT's MCP2515.
dtparam=spi=on
$MARK_END
CFG
if ! grep -q '^dtoverlay=mcp2515' "$CONFIG"; then
    echo "WARNING: no mcp2515 overlay in $CONFIG, so can0 will never appear and the"
    echo "dashboard will not start. For the Waveshare HAT, after reading the crystal's"
    echo "marking (12.000 = 12 MHz), add:"
    echo "  dtoverlay=mcp2515-can0,oscillator=12000000,interrupt=25,spimaxfrequency=2000000"
    echo "(docs/hardware/pi-setup.md Stage 3, mvp-week48-plan.md §4.1)"
fi

step "Kernel command line ($CMDLINE)"
cp -n "$CMDLINE" "$CMDLINE.before-dashboard" || true
line="$(head -n1 "$CMDLINE")"
# Kernel messages go to tty3, which is never shown, instead of the panel.
line="$(echo "$line" | sed -E 's/(^| )console=tty1( |$)/\1console=tty3\2/')"
# No boot splash: without 'splash' Plymouth draws nothing.
line="$(echo "$line" | sed -E 's/(^| )splash( |$)/ /g')"
# Drop our own earlier tokens, then add them again with current values.
line="$(echo "$line" | sed -E 's/(^| )(quiet|loglevel=[0-9]+|logo\.nologo|vt\.global_cursor_default=[0-9]+|consoleblank=[0-9]+|systemd\.show_status=[a-z]+|rd\.udev\.log_level=[0-9]+|video=HDMI-A-1:[^ ]+)//g')"
# video=...D forces the HDMI output on even if the panel powers up after the Pi
# and the Pi saw no monitor at boot (both come up from the same 12 V together).
line="$line quiet loglevel=3 logo.nologo vt.global_cursor_default=0 consoleblank=0"
line="$line systemd.show_status=false rd.udev.log_level=3 video=HDMI-A-1:${MODE}@60D"
echo "$line" | tr -s ' ' | sed 's/^ //' > "$CMDLINE"
echo "Now: $(cat "$CMDLINE")"

step "Boot to the dashboard, not the desktop"
systemctl set-default multi-user.target
systemctl disable getty@tty1.service 2>/dev/null || true
systemctl daemon-reload
systemctl enable solar-dashboard.service solar-can.service

step "Switch off what slows the boot or writes to the card"
for unit in NetworkManager-wait-online.service \
            apt-daily.timer apt-daily-upgrade.timer man-db.timer \
            dphys-swapfile.service; do
    if systemctl list-unit-files "$unit" >/dev/null 2>&1 \
       && systemctl list-unit-files "$unit" | grep -q "^$unit"; then
        systemctl disable --now "$unit" 2>/dev/null || true
        echo "disabled $unit"
    fi
done
# cloud-init applies Raspberry Pi Imager's settings on the first boot only.
if [ -d /etc/cloud ]; then
    touch /etc/cloud/cloud-init.disabled
    echo "disabled cloud-init"
fi

step "Done"
cat <<MSG
Next:
  1. Install the dashboard:      ./deploy/pi/install-dashboard.sh
  2. Reboot and check it comes up on its own:  sudo reboot
  3. When it works, make the card read-only:   sudo dashboard-readonly on && sudo reboot
SSH still works for maintenance (Wi-Fi is left on).
MSG
