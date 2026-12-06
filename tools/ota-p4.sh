#!/bin/sh
# Sends the last build to the P4 display over WiFi.
#
#   tools/ota-p4.sh                 to http://marax-display.local
#   tools/ota-p4.sh 192.168.1.50    to an address, when .local names don't resolve
#
# Build first with `idf.py build` in timer-p4/. The password is OTA_PASSWORD from
# timer-p4/secrets.h. The display restarts into the new build and goes back to the old
# one by itself if the new one doesn't reach the network.
set -eu
cd "$(dirname "$0")/.."
HOST=${1:-marax-display.local}
BIN=timer-p4/build/marax-display.bin
PASSWORD=$(sed -n 's/^#define OTA_PASSWORD "\(.*\)"/\1/p' timer-p4/secrets.h)
[ -f "$BIN" ] || { echo "No build at $BIN, run idf.py build in timer-p4/ first." >&2; exit 1; }
[ -n "$PASSWORD" ] || { echo "No OTA_PASSWORD in timer-p4/secrets.h." >&2; exit 1; }
echo "Sending $(du -h "$BIN" | cut -f1) to $HOST..."
curl --fail-with-body -sS --max-time 180 -H "X-OTA-Password: $PASSWORD" \
  -H "Content-Type: application/octet-stream" --data-binary "@$BIN" "http://$HOST/ota"
