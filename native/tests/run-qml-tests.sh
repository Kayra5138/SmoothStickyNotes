#!/usr/bin/env bash
# Runs the widget's QML tests against the built plugin, with a throwaway
# config and notes folder (never the real ones).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/config" "$TMP/notes"
printf '[General]\nFolder=%s\n' "$TMP/notes" > "$TMP/config/stickynotesrc"
XDG_CONFIG_HOME="$TMP/config" QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}" \
    /usr/lib/qt6/bin/qmltestrunner -import "$ROOT/build/qml" -input "$ROOT/native/tests/qml" "$@"
