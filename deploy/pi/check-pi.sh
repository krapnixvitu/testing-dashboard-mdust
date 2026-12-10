#!/bin/bash
# ok/warn/fail always succeed, so `test && ok || fail` is safe here.
# shellcheck disable=SC2015,SC1091
# Check that this Pi is set up to be the car's screen, and say plainly what is not.
#   ./deploy/pi/check-pi.sh            everything, on a Pi that has rebooted since setup
#   ./deploy/pi/check-pi.sh --setup    only what setup-pi.sh itself can make true
#
# Read-only checks: this script changes nothing. Run it after every change and
# before the Pi goes in the car. Exit code 0 means no FAIL lines.
set -uo pipefail

MODE=full
[ "${1:-}" = "--setup" ] && MODE=setup

BOOT=/boot/firmware
fails=0
warns=0
ok()   { printf '  ok    %s\n' "$*"; }
warn() { printf '  WARN  %s\n' "$*"; warns=$((warns + 1)); }
fail() { printf '  FAIL  %s\n' "$*"; fails=$((fails + 1)); }
section() { printf '\n%s\n' "$*"; }

has_token() { tr ' ' '\n' < "$BOOT/cmdline.txt" | grep -qx -- "$1"; }

section "Boot files"
if [ "$(wc -l < "$BOOT/cmdline.txt")" -le 1 ]; then ok "cmdline.txt is one line"
else fail "cmdline.txt has more than one line: the kernel reads only the first"; fi
for t in console=tty3 quiet logo.nologo vt.global_cursor_default=0 consoleblank=0 \
         plymouth.enable=0 systemd.show_status=false panic=5; do
    if has_token "$t"; then ok "cmdline.txt has $t"; else fail "cmdline.txt is missing $t (rerun setup-pi.sh)"; fi
done
if has_token splash; then fail "cmdline.txt still has 'splash'"; else ok "no boot splash"; fi
if has_token console=tty1; then fail "cmdline.txt still sends the console to tty1 (the panel)"; fi
if tr ' ' '\n' < "$BOOT/cmdline.txt" | grep -q '^video=HDMI-A-1:.*D$'; then
    ok "HDMI forced on: $(tr ' ' '\n' < "$BOOT/cmdline.txt" | grep '^video=HDMI-A-1')"
else fail "HDMI not forced on (video=HDMI-A-1:...D); a late panel would stay black"; fi
for l in disable_splash=1 dtparam=spi=on; do
    if grep -qx "$l" "$BOOT/config.txt"; then ok "config.txt has $l"; else fail "config.txt is missing $l"; fi
done
if grep -q '^dtoverlay=mcp2515' "$BOOT/config.txt"; then ok "$(grep '^dtoverlay=mcp2515' "$BOOT/config.txt")"
else fail "config.txt has no mcp2515 overlay: can0 will never exist"; fi

section "Start-up"
if [ "$(systemctl get-default)" = multi-user.target ]; then ok "boots without the desktop"
else fail "boots to $(systemctl get-default), so the desktop starts"; fi
if systemctl is-enabled -q getty@tty1.service 2>/dev/null; then fail "login prompt on tty1 is enabled"
else ok "no login prompt on the panel"; fi
for u in solar-dashboard.service solar-can.service; do
    if systemctl is-enabled -q "$u" 2>/dev/null; then ok "$u enabled"; else fail "$u not enabled"; fi
done
if [ -x /opt/solar-dashboard/SolarDashboard ]; then
    ok "dashboard installed: $(cat /opt/solar-dashboard/VERSION 2>/dev/null || echo 'version unknown')"
else fail "no /opt/solar-dashboard/SolarDashboard (run install-dashboard.sh)"; fi
if ls /usr/lib/*/qt6/plugins/platforms/libqeglfs.so >/dev/null 2>&1; then ok "Qt EGLFS plugin present"
else fail "Qt EGLFS plugin missing (sudo apt install qt6-qpa-plugins)"; fi
args="$(. /etc/solar-dashboard/dashboard.env 2>/dev/null; echo "${DASHBOARD_ARGS:-}")"
case " $args " in *" --kiosk "*) ok "flags: $args" ;; *) fail "flags lack --kiosk: '$args'" ;; esac
case " $args " in *" --simulate "*) fail "flags include --simulate: the car would show FAKE data" ;; esac

section "Power loss"
if [ "$(systemctl show -p RuntimeWatchdogUSec --value)" != "0" ] && \
   [ "$(systemctl show -p RuntimeWatchdogUSec --value)" != "infinity" ]; then
    ok "hardware watchdog: $(systemctl show -p RuntimeWatchdogUSec --value)"
elif [ "$MODE" = setup ]; then ok "hardware watchdog configured (active after reboot)"
else fail "hardware watchdog off"; fi
if [ -f /etc/systemd/journald.conf.d/50-solar-dashboard.conf ]; then ok "logs kept in RAM"
else fail "journal may write to the card"; fi
if swapon --show=TYPE --noheadings | grep -qx file; then fail "a swap file on the card is active"
else ok "no swap file on the card"; fi
if dpkg -s overlayroot >/dev/null 2>&1; then ok "overlayroot installed"
else fail "overlayroot not installed: dashboard-readonly on would need internet"; fi

if [ "$MODE" = full ]; then
    if [ "$(findmnt -n -o FSTYPE /)" = overlay ]; then ok "root filesystem read-only (overlay)"
    else warn "root filesystem WRITABLE: fine on the bench, not in the car (dashboard-readonly on)"; fi
    if findmnt -n -o OPTIONS "$BOOT" | grep -qE '(^|,)ro(,|$)'; then ok "boot partition read-only"
    else warn "boot partition writable: not in the car"; fi

    section "Running now"
    if systemctl is-active -q solar-dashboard.service; then
        pid="$(systemctl show -p MainPID --value solar-dashboard.service)"
        cmd="$(tr '\0' ' ' < "/proc/$pid/cmdline" 2>/dev/null)"
        ok "dashboard running: $cmd"
        case "$cmd" in *SolarDashboard*) ;; *) warn "main process is not SolarDashboard yet (still waiting for can0?)" ;; esac
        restarts="$(systemctl show -p NRestarts --value solar-dashboard.service)"
        if [ "${restarts:-0}" -eq 0 ]; then ok "no restarts since boot"
        else warn "restarted $restarts times since boot: journalctl -u solar-dashboard -b"; fi
        start_us="$(systemctl show -p ExecMainStartTimestampMonotonic --value solar-dashboard.service)"
        if [ "${start_us:-0}" -gt 0 ]; then
            ok "dashboard started $(awk -v u="$start_us" 'BEGIN { printf "%.1f", u / 1e6 }') s after the kernel (add ~3-4 s of firmware before that)"
        fi
    else fail "dashboard not running: journalctl -u solar-dashboard -b"; fi
    if [ -e /sys/class/net/can0 ]; then
        d="$(ip -details link show can0)"
        if echo "$d" | grep -q '[<,]UP[,>]'; then ok "can0 up"; else fail "can0 exists but is down: journalctl -u solar-can -b"; fi
        echo "$d" | grep -q 'LISTEN-ONLY' && ok "can0 listen-only" || warn "can0 not listen-only"
        br="$(echo "$d" | grep -o 'bitrate [0-9]*' | head -n1)"
        [ "$br" = "bitrate 500000" ] && ok "can0 $br" || fail "can0 ${br:-bitrate unknown}, car is 500000"
        st="$(echo "$d" | grep -oE 'can (<[^>]*> )?state [A-Z-]+' | sed 's/.*state/state/' | head -n1)"
        [ "$st" = "state ERROR-ACTIVE" ] && ok "can0 $st" || warn "can0 ${st:-state unknown}"
    else fail "no can0: is the HAT wired? dmesg | grep -i mcp"; fi
    if command -v vcgencmd >/dev/null; then
        t="$(vcgencmd get_throttled 2>/dev/null)"
        [ "$t" = "throttled=0x0" ] && ok "power and temperature never limited since boot" \
            || warn "$t: under-voltage or overheating since boot (bit 0/16 = voltage, 2/18 = temperature)"
        ok "temperature $(vcgencmd measure_temp 2>/dev/null | cut -d= -f2)"
    fi
fi

printf '\n%d FAIL, %d WARN\n' "$fails" "$warns"
[ "$fails" -eq 0 ]
