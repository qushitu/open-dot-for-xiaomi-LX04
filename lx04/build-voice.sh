#!/usr/bin/env bash
set -euo pipefail
project="$(cd "$(dirname "$0")" && pwd)"
dev="${LX04_BUILD_ROOT:?Set LX04_BUILD_ROOT to your device-specific linux-dev folder}"
host="${LX04_RELAY_HOST:?Set your relay IPv4 address}"
port="${LX04_RELAY_PORT:-18746}"
python3 - "$host" "$port" <<'PY'
import ipaddress,sys
ipaddress.IPv4Address(sys.argv[1])
assert 1<=int(sys.argv[2])<=65535
PY
sys="$dev/wifi-build/sysroot/usr"
out="${LX04_VOICE_BUILD:-$dev/voice-build}"
mkdir -p "$out/ui"
arm-linux-gnueabihf-gcc -O2 -static -Wall -Wextra \
    "-DRELAY=\"$host\"" "-DPORT=$port" \
    -I "$dev/tinyalsa-1.1.1/include" -I "$sys/include" -I "$sys/include/arm-linux-gnueabihf" \
    "$project/src/voice-terminal.c" "$dev/tinyalsa-1.1.1/src/libtinyalsa.a" \
    -L "$sys/lib/arm-linux-gnueabihf" -lssl -lcrypto -lz -lzstd -ljitterentropy -lpthread -ldl -lm \
    -o "$out/lx04-voice"
python3 "$project/make-ui.py" "$out/ui"
sha256sum "$out/lx04-voice"
