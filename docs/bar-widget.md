# Native Omarchy Bar Widget (`westfarthing.bar`)

![Westfarthing bar widget on Omarchy](bar-widget.png)

Westfarthing ships an opt-in native Quickshell bar widget plugin
(`westfarthing.bar`) installed under `~/.config/omarchy/plugins/westfarthing.bar/`
either from the [Omarchy Plugin Marketplace](https://plugins.omarchy.org/plugin.html?id=westfarthing.bar)
(`omarchy plugin add https://github.com/AdamMcIntosh/westfarthing-bar --enable`)
or by running the opt-in `~/.local/share/westfarthing/setup-desktop` helper
(which preserves any existing `westfarthing.bar` and `westfarthing.firefly` files).

## Adding or removing the widget on the Omarchy bar

Place the widget on your bar (for example, in the `right` section):

```sh
omarchy bar put westfarthing.bar --section right
```

Move or disable it at any time with standard Omarchy commands:

```sh
omarchy bar move westfarthing.bar --after omarchy.tray
omarchy plugin disable westfarthing.bar
```

If you use `westfarthing.bar` as your primary launcher and Owl control, you do
not need to run `westfarthing --tray` alongside it (or you can leave the legacy
`QSystemTrayIcon` unpinned inside Omarchy's `<` tray drawer).

## Controls and behavior

- **Left-click** the Owl icon (`󰏒`) on the bar to open or close the native
  Omarchy `PopupCard`:
  - **Magpie** header button opens the full searchable command palette.
  - **Owl — Keep Awake** card shows live watch state and end time, with
    one-click `30m`, `1h`, `2h`, `∞`, and `Stop` pills.
  - **6-category selector** (`Clipboard`, `Files`, `Windows`, `Input`,
    `Displays`, `System`) lists all 29 interactive Westfarthing tools for
    one-click launch without nested platform submenus. If `westfarthing.bar`
    was installed standalone from the Omarchy Plugin Marketplace before the
    `westfarthing` binary is present, the popup shows a guided **Install
    Westfarthing (30 tools)** card (`install-suite.sh`) instead of dead launcher
    rows.
- **Right-click** the Owl icon on the bar to quick-toggle indefinite **Owl**
  keep-awake on or off directly without opening the popup.
- **Zero idle overhead:** While Owl is off, `westfarthing.bar` runs zero timers
  and zero child processes. While Owl is active, a scoped
  `org.freedesktop.ScreenSaver` inhibitor process holds the session awake
  (showing remaining minutes like `󰏒 29m` on horizontal bars for timed
  sessions) and releases automatically on **Stop**, timer expiry, idle-service
  restart, or shell reload.
- **Live theme, language, and RTL:** Follows Omarchy's active theme, bar
  position, motion settings (`Style.duration`), and live language switches
  (English, Danish, and mirrored Arabic RTL).

## Saved profiles and preferences

The popup now includes **Bowerbird — Saved profiles**, opening the full app's
Profiles page with `westfarthing --settings --settings-profiles`. The updated app
can save/export wallpapers, user launchers and Hyprland bindings, and both WoW
`WTF` and `Interface` folders. Restore preview, backups, and undo live in Bowerbird;
see [Desktop Settings](desktop-settings.md#portable-files-schema-3).

Stars pin tools above the categories. **Plugin settings** reorders favorites,
controls tool visibility/default category/right-click action, and changes Owl
presets. Preferences live in Omarchy's shell.json entry and survive plugin-file
updates. The suite's bundled plugin now includes the same settings components
as the standalone plugin. Existing installed plugins are still preserved by
`setup-desktop`; update those explicitly through their normal update flow.
