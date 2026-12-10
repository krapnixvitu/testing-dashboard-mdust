#!/bin/bash
# Build SolarDashboard from this checkout and install it as the in-car binary.
#   ./deploy/pi/install-dashboard.sh        (from the repository root, on the Pi)
set -euo pipefail

if [ "$(findmnt -n -o FSTYPE /)" = overlay ]; then
    echo "The read-only root is on: an install now would vanish at the next power-off." >&2
    echo "Run: sudo dashboard-readonly off && sudo reboot, then try again." >&2
    exit 1
fi

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT"
cmake -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release -j"$(nproc)"
sudo install -D -m 0755 build-release/SolarDashboard /opt/solar-dashboard/SolarDashboard
# Record what is installed, for the pits: `cat /opt/solar-dashboard/VERSION`
git -C "$ROOT" describe --always --dirty --tags 2>/dev/null \
    | sudo tee /opt/solar-dashboard/VERSION >/dev/null || true
sudo systemctl restart solar-dashboard.service
echo "Installed $(cat /opt/solar-dashboard/VERSION 2>/dev/null) and restarted the dashboard."
