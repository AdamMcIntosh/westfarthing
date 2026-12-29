#!/bin/bash
set -euo pipefail
helper=$(realpath "$1")
workspace=$(mktemp -d)
trap 'rm -rf "$workspace"' EXIT
export XDG_STATE_HOME="$workspace/state"
export LOG="$workspace/calls"
mkdir "$workspace/bin"
cat > "$workspace/bin/omarchy" <<'MOCK'
#!/bin/bash
printf '%s\n' "$*" >> "$LOG"
exit "${FAIL:-0}"
MOCK
chmod +x "$workspace/bin/omarchy"
export PATH="$workspace/bin:$PATH"
# Production intentionally skips root (including root-run package builders).
if (( EUID == 0 )); then
  bash "$helper"
  [[ ! -e "$LOG" ]]
  exit 0
fi
export FAIL=1
if bash "$helper"; then exit 1; fi
[[ ! -e "$XDG_STATE_HOME/westfarthing/firefly-dock-v1" ]]
export FAIL=0
bash "$helper"
[[ -f "$XDG_STATE_HOME/westfarthing/firefly-dock-v1" ]]
[[ $(wc -l < "$LOG") == 2 ]]
[[ $(tail -1 "$LOG") == 'dock pin westfarthing-ost-in-edhil' ]]
# A subsequent run must not re-pin an entry the user removed.
bash "$helper"
[[ $(wc -l < "$LOG") == 2 ]]

# Installed layout: register the service once, update files without re-pinning.
mkdir -p "$workspace/installed/plugins/westfarthing.firefly"
cp "$helper" "$workspace/installed/setup-desktop"
printf 'test manifest' > "$workspace/installed/plugins/westfarthing.firefly/manifest.json"
printf 'test service' > "$workspace/installed/plugins/westfarthing.firefly/Firefly.qml"
cp "$workspace/bin/omarchy" "$workspace/bin/omarchy-shell"
export XDG_CONFIG_HOME="$workspace/config"
bash "$workspace/installed/setup-desktop"
[[ $(tail -1 "$LOG") == 'plugin enable westfarthing.firefly' ]]
[[ $(wc -l < "$LOG") == 4 ]]
bash "$workspace/installed/setup-desktop"
[[ $(wc -l < "$LOG") == 4 ]]

# Bar widget plugin is synced and rescanned when updated, without forcing bar placement.
mkdir -p "$workspace/installed/plugins/westfarthing.bar/i18n"
for f in manifest.json BarModel.js BarWidget.qml PluginSettings.qml ToolRow.qml i18n/en.json i18n/da.json i18n/ar.json; do
  printf 'test %s' "$f" > "$workspace/installed/plugins/westfarthing.bar/$f"
done
printf '#!/usr/bin/python3\n' > "$workspace/installed/plugins/westfarthing.bar/inhibit.py"
bash "$workspace/installed/setup-desktop"
[[ -x "$XDG_CONFIG_HOME/omarchy/plugins/westfarthing.bar/inhibit.py" ]]
[[ -f "$XDG_CONFIG_HOME/omarchy/plugins/westfarthing.bar/i18n/ar.json" ]]
[[ $(tail -1 "$LOG") == 'shell rescanPlugins' ]]
[[ $(wc -l < "$LOG") == 5 ]]
bash "$workspace/installed/setup-desktop"
[[ $(wc -l < "$LOG") == 5 ]]

# Pre-existing Firefly files in another config home must be preserved untouched
# and never overwritten or force-enabled.
export XDG_CONFIG_HOME="$workspace/existing-config"
mkdir -p "$XDG_CONFIG_HOME/omarchy/plugins/westfarthing.firefly"
printf 'custom-user-manifest' > "$XDG_CONFIG_HOME/omarchy/plugins/westfarthing.firefly/manifest.json"
printf 'custom-user-firefly' > "$XDG_CONFIG_HOME/omarchy/plugins/westfarthing.firefly/Firefly.qml"
bash "$workspace/installed/setup-desktop"
[[ "$(cat "$XDG_CONFIG_HOME/omarchy/plugins/westfarthing.firefly/manifest.json")" == "custom-user-manifest" ]]
[[ "$(cat "$XDG_CONFIG_HOME/omarchy/plugins/westfarthing.firefly/Firefly.qml")" == "custom-user-firefly" ]]
[[ ! -e "$XDG_CONFIG_HOME/omarchy/plugins/westfarthing.firefly/.enabled-by-setup" ]]

# Even a partially populated pre-existing Firefly directory must not have files added.
export XDG_CONFIG_HOME="$workspace/partial-config"
mkdir -p "$XDG_CONFIG_HOME/omarchy/plugins/westfarthing.firefly"
printf 'custom-only-manifest' > "$XDG_CONFIG_HOME/omarchy/plugins/westfarthing.firefly/manifest.json"
bash "$workspace/installed/setup-desktop"
[[ "$(cat "$XDG_CONFIG_HOME/omarchy/plugins/westfarthing.firefly/manifest.json")" == "custom-only-manifest" ]]
[[ ! -e "$XDG_CONFIG_HOME/omarchy/plugins/westfarthing.firefly/Firefly.qml" ]]
