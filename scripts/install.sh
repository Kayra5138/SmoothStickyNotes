#!/usr/bin/env bash
# Builds and installs Smooth Sticky Notes for the current user:
#   - StickyNotes.Core QML plugin → ~/.local/lib/qt6/qml
#   - the "Smooth Sticky Note" desktop widget → ~/.local/share/plasma/plasmoids
# Then run scripts/reload-plasma.sh (Plasma caches QML and plugins).
# (For a system-wide install, a package uses cmake --install instead.)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QML_DIR="$HOME/.local/lib/qt6/qml"
ENV_FILE="$HOME/.config/environment.d/50-stickynotes.conf"

# --- native plugin -----------------------------------------------------------
GENERATOR="Unix Makefiles"
command -v ninja >/dev/null 2>&1 && GENERATOR="Ninja"
[ -f "$ROOT/build/CMakeCache.txt" ] || cmake -S "$ROOT" -B "$ROOT/build" -G "$GENERATOR" -DCMAKE_BUILD_TYPE=Release
cmake --build "$ROOT/build"
for t in tst_mdline tst_notefile tst_noteeditor tst_drawing; do
    QT_QPA_PLATFORM=offscreen "$ROOT/build/$t" -silent
done
"$ROOT/native/tests/run-qml-tests.sh" -silent

# plasmashell keeps the old .so mapped: never overwrite it in place. Copy each
# file next to its destination, then rename over it (atomic, old inode survives).
SRC="$ROOT/build/qml/StickyNotes/Core"
DST="$QML_DIR/StickyNotes/Core"
mkdir -p "$DST"
for f in qmldir stickynotes_core.qmltypes libstickynotes_core.so; do
    cp "$SRC/$f" "$DST/.$f.new"
    mv -f "$DST/.$f.new" "$DST/$f"
done
echo "Installed StickyNotes.Core → $DST"

# --- make plasmashell find it ------------------------------------------------
# Another project may already put this folder on the path; only add it if not.
if ! grep -qs "$QML_DIR" "$HOME"/.config/environment.d/*.conf; then
    mkdir -p "$(dirname "$ENV_FILE")"
    printf 'QML_IMPORT_PATH=%s${QML_IMPORT_PATH:+:$QML_IMPORT_PATH}\n' "$QML_DIR" > "$ENV_FILE"
    echo "Wrote $ENV_FILE (applies to new logins)"
fi
case ":$(systemctl --user show-environment | sed -n 's/^QML_IMPORT_PATH=//p'):" in
    *":$QML_DIR:"*) ;;
    *)
        systemctl --user set-environment "QML_IMPORT_PATH=$QML_DIR"
        echo "Set QML_IMPORT_PATH for this session's user services"
        ;;
esac

# --- widget ------------------------------------------------------------------
if kpackagetool6 -t Plasma/Applet -s stickynotes.note >/dev/null 2>&1; then
    kpackagetool6 -t Plasma/Applet -u "$ROOT/applet" >/dev/null
    echo "Upgraded the Smooth Sticky Note widget. Run scripts/reload-plasma.sh to load the new version."
else
    kpackagetool6 -t Plasma/Applet -i "$ROOT/applet" >/dev/null
    echo "Installed the Smooth Sticky Note widget. Run scripts/reload-plasma.sh, then add \"Smooth Sticky Note\" from the desktop's \"Add Widgets…\""
fi
