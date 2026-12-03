#!/usr/bin/env bash
# Runs the widget's QML tests against the built plugin, with a throwaway
# config and a throwaway vault (never the real ones). Sound is never played
# or recorded: the tests swap in fake programs from $TMP/bin.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
VAULT="$TMP/vault"
mkdir -p "$TMP/config" "$VAULT/.obsidian" "$VAULT/stickynotes" "$VAULT/_ekler" "$TMP/bin" "$TMP/scratch"
printf '{"attachmentFolderPath": "_ekler"}' > "$VAULT/.obsidian/app.json"
printf '[General]\nFolder=%s\n' "$VAULT/stickynotes" > "$TMP/config/stickynotesrc"

# A 40×20 picture
python3 - "$VAULT/_ekler/red.png" <<'PY'
import struct, sys, zlib
w, h = 40, 20
raw = b"".join(b"\x00" + b"\xe0\x40\x40\xff" * w for _ in range(h))
def chunk(t, d):
    return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
open(sys.argv[1], "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
                               + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))
PY
# A second of sound, when ffmpeg is there
if command -v ffmpeg >/dev/null; then
    ffmpeg -loglevel error -f lavfi -i "sine=frequency=440:duration=1" "$VAULT/_ekler/tone.mp3"
fi
# Stand-ins for pw-play and pw-record
cat > "$TMP/bin/fake-play" <<'SH'
#!/bin/sh
# like pw-play: headerless sound on stdin needs --raw
case " $* " in *" - "*) case " $* " in *" --raw "*) ;; *) echo "stdin needs --raw" >&2; exit 1;; esac;; esac
cat > /dev/null
sleep 1
SH
printf '#!/bin/sh\nfor a; do last=$a; done\ntrap '\''printf end >> "$last"; exit 0'\'' TERM\nprintf start > "$last"\nwhile :; do sleep 0.02; done\n' > "$TMP/bin/fake-record"
chmod +x "$TMP/bin/"*

XDG_CONFIG_HOME="$TMP/config" QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}" \
    /usr/lib/qt6/bin/qmltestrunner -import "$ROOT/build/qml" -input "$ROOT/native/tests/qml" "$@"
