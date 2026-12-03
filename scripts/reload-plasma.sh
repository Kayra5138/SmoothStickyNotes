#!/usr/bin/env bash
# Restarts plasmashell so it loads the installed widget and plugin. Desktop and panels blink for a second.
set -euo pipefail
systemctl --user restart plasma-plasmashell.service
