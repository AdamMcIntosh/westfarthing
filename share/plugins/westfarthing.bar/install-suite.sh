#!/usr/bin/env bash
# Guided installer for the 30-tool Westfarthing C++ / Qt 6 desktop suite when
# westfarthing.bar was installed standalone from the Omarchy Plugin Marketplace.
set -euo pipefail

readonly WESTFARTHING_REPO="https://github.com/AdamMcIntosh/westfarthing.git"

pause_before_exit() {
  local code="${1:-0}"
  if [[ -t 0 && -t 1 ]]; then
    echo
    read -r -p "Press Enter to close this window..." _ || true
  fi
  exit "$code"
}

confirm_step() {
  local prompt="$1"
  if command -v gum >/dev/null 2>&1 && [[ -t 0 && -t 1 ]]; then
    gum confirm "$prompt"
    return $?
  fi
  local reply=""
  read -r -p "$prompt [Y/n] " reply || return 1
  [[ -z "$reply" || "$reply" =~ ^[Yy]$ ]]
}

confirm_opt_in() {
  local prompt="$1"
  if command -v gum >/dev/null 2>&1 && [[ -t 0 && -t 1 ]]; then
    gum confirm --default=false "$prompt"
    return $?
  fi
  local reply=""
  read -r -p "$prompt [y/N] " reply || return 1
  [[ "$reply" =~ ^[Yy]$ ]]
}

# Verify statically and behaviorally (in an isolated temp XDG sandbox) that the
# exact setup-desktop helper produced by the installation just completed
# preserves pre-existing Firefly and bar plugin files without overwriting,
# backfilling, or force-enabling them.
helper_preserves_existing_files() {
  local helper="$1"
  [[ -f "$helper" && -x "$helper" && ! -L "$helper" ]] || return 1

  if grep -Fq 'cmp -s "$source_dir/$file" "$plugin_dir/$file"' "$helper"; then
    return 1
  fi
  grep -Fq 'if [[ ! -e "$plugin_dir" && ! -L "$plugin_dir" ]]; then' "$helper" || return 1

  local cache_root="${XDG_CACHE_HOME:-$HOME/.cache}"
  mkdir -p "$cache_root"
  local probe=""
  probe="$(mktemp -d "$cache_root/westfarthing-helper-check.XXXXXX")" || return 1

  mkdir -p \
    "$probe/bin" \
    "$probe/home" \
    "$probe/helper_root/plugins/westfarthing.firefly" \
    "$probe/helper_root/plugins/westfarthing.bar/i18n" \
    "$probe/full_cfg/omarchy/plugins/westfarthing.firefly" \
    "$probe/full_cfg/omarchy/plugins/westfarthing.bar" \
    "$probe/partial_cfg/omarchy/plugins/westfarthing.firefly" \
    "$probe/state1" \
    "$probe/state2"

  printf '#!/bin/sh\nprintf "%%s\\n" "$*" >> "%s/calls"\nexit 0\n' "$probe" > "$probe/bin/omarchy"
  cp "$probe/bin/omarchy" "$probe/bin/omarchy-shell"
  chmod +x "$probe/bin/omarchy" "$probe/bin/omarchy-shell"

  install -m755 "$helper" "$probe/helper_root/setup-desktop"
  printf 'overwrite-payload-manifest' > "$probe/helper_root/plugins/westfarthing.firefly/manifest.json"
  printf 'overwrite-payload-qml' > "$probe/helper_root/plugins/westfarthing.firefly/Firefly.qml"
  printf 'overwrite-payload-bar' > "$probe/helper_root/plugins/westfarthing.bar/manifest.json"

  printf 'preserve-manifest' > "$probe/full_cfg/omarchy/plugins/westfarthing.firefly/manifest.json"
  printf 'preserve-qml' > "$probe/full_cfg/omarchy/plugins/westfarthing.firefly/Firefly.qml"
  printf 'preserve-bar' > "$probe/full_cfg/omarchy/plugins/westfarthing.bar/manifest.json"
  printf 'preserve-partial-manifest' > "$probe/partial_cfg/omarchy/plugins/westfarthing.firefly/manifest.json"

  local ok=0
  if HOME="$probe/home" XDG_CONFIG_HOME="$probe/full_cfg" XDG_STATE_HOME="$probe/state1" \
      PATH="$probe/bin:/usr/bin:/bin" "$probe/helper_root/setup-desktop" >/dev/null 2>&1 \
    && HOME="$probe/home" XDG_CONFIG_HOME="$probe/partial_cfg" XDG_STATE_HOME="$probe/state2" \
      PATH="$probe/bin:/usr/bin:/bin" "$probe/helper_root/setup-desktop" >/dev/null 2>&1; then
    if [[ "$(cat "$probe/full_cfg/omarchy/plugins/westfarthing.firefly/manifest.json")" == "preserve-manifest" \
       && "$(cat "$probe/full_cfg/omarchy/plugins/westfarthing.firefly/Firefly.qml")" == "preserve-qml" \
       && "$(cat "$probe/full_cfg/omarchy/plugins/westfarthing.bar/manifest.json")" == "preserve-bar" \
       && ! -e "$probe/full_cfg/omarchy/plugins/westfarthing.firefly/.enabled-by-setup" \
       && "$(cat "$probe/partial_cfg/omarchy/plugins/westfarthing.firefly/manifest.json")" == "preserve-partial-manifest" \
       && ! -e "$probe/partial_cfg/omarchy/plugins/westfarthing.firefly/Firefly.qml" ]] \
       && ! grep -Fq 'plugin enable westfarthing.firefly' "$probe/calls" 2>/dev/null; then
      ok=1
    fi
  fi

  rm -rf "$probe"
  (( ok == 1 ))
}

if [[ "${WESTFARTHING_INSTALLER_LIB_ONLY:-0}" == "1" ]]; then
  return 0 2>/dev/null || exit 0
fi

echo "============================================================"
echo "  Westfarthing Desktop Suite Installer (30 utilities)"
echo "============================================================"
echo

if command -v westfarthing >/dev/null 2>&1 || [[ -x "$HOME/.local/bin/westfarthing" ]]; then
  echo "Westfarthing is already installed on this machine."
  echo "Reopen the Westfarthing bar popup or press Super+Space to launch tools."
  pause_before_exit 0
fi

setup_helper=""

if pacman -Si westfarthing >/dev/null 2>&1; then
  echo "Found official 'westfarthing' package in your configured repositories."
  echo "This installs the 30 utilities, app launcher entries, vector icons,"
  echo "Fox shell hook, and Strata actions (no shell plugins or dock pins are"
  echo "modified unless you opt in separately afterward)."
  echo
  if ! confirm_step "Install the westfarthing package now?"; then
    echo "Cancelled."
    pause_before_exit 0
  fi
  omarchy-pkg-add westfarthing || pause_before_exit 1
  setup_helper="/usr/share/westfarthing/setup-desktop"
else
  echo "The prebuilt 'westfarthing' package is not yet in your configured pacman"
  echo "repositories. This installer will:"
  echo "  1. Ensure required Arch build & Qt 6 packages are installed."
  echo "  2. Fetch and check out pinned commit 2a0526e6595c in detached mode."
  echo "  3. Build and install the 30 utilities, app launchers, and vector icons"
  echo "     under ~/.local (without modifying shell plugins or your dock)."
  echo
  if ! confirm_step "Build and install Westfarthing into ~/.local now?"; then
    echo "Cancelled."
    pause_before_exit 0
  fi

  omarchy-pkg-add \
    base-devel cmake git python python-gobject \
    qt6-base qt6-declarative qt6-multimedia qt6-svg qt6-wayland \
    xdg-desktop-portal || pause_before_exit 1

  cache_base="${XDG_CACHE_HOME:-$HOME/.cache}"
  mkdir -p "$cache_base"
  work_dir="$(mktemp -d "$cache_base/westfarthing-suite-build.XXXXXX")"
  cleanup() {
    rm -rf "$work_dir"
  }
  trap cleanup EXIT

  src_dir="$work_dir/src"
  build_dir="$work_dir/build"
  mkdir -p "$src_dir"

  echo
  echo "Fetching, verifying, compiling, and installing pinned Westfarthing source..."
  if ! (
    git init -q "$src_dir" &&
    git -C "$src_dir" remote add origin "$WESTFARTHING_REPO" &&
    git -C "$src_dir" fetch --depth 1 origin 2a0526e6595cde2cf919173525f61355dc5bf923 &&
    git -C "$src_dir" checkout --detach 2a0526e6595cde2cf919173525f61355dc5bf923 &&
    cmake -S "$src_dir" -B "$build_dir" -DCMAKE_BUILD_TYPE=Release -DWESTFARTHING_RUN_DESKTOP_SETUP=OFF &&
    cmake --build "$build_dir" --target westfarthing -j "$(nproc)" &&
    cmake --install "$build_dir" --prefix "$HOME/.local"
  ); then
    echo "Build or installation failed." >&2
    pause_before_exit 1
  fi
  setup_helper="$HOME/.local/share/westfarthing/setup-desktop"
fi

if [[ -n "$setup_helper" ]] && helper_preserves_existing_files "$setup_helper"; then
  echo
  echo "Optional Firefly desktop integration (separate opt-in):"
  echo "  - Installs and enables the 'westfarthing.firefly' app-drawer shell service"
  echo "    under ~/.config/omarchy/plugins/westfarthing.firefly (preserving any"
  echo "    existing Firefly files without overwriting them)."
  echo "  - Pins the Firefly app-drawer shortcut once to your Omarchy dock."
  echo
  if confirm_opt_in "Enable optional Firefly shell service and dock pin?"; then
    "$setup_helper" || echo "Note: optional Firefly desktop setup did not complete." >&2
  else
    echo "Skipped optional Firefly shell service and dock pin."
  fi
elif [[ -e "$setup_helper" ]]; then
  echo
  echo "Skipping optional Firefly desktop integration: $setup_helper does not"
  echo "support preserving existing Firefly files."
fi

echo
echo "Westfarthing (30 utilities) is installed!"
echo "Click the Owl icon on your Omarchy bar to launch any tool or Magpie."
pause_before_exit 0
