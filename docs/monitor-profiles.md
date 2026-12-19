# Cuttlefish — Monitor Profiles

Open **Cuttlefish — Monitor Profiles** from the launcher, or run
`westfarthing --monitors`. Refresh discovers DDC/CI monitors and reads supported
brightness, contrast, and monitor speaker volume. This uses the same `ddcutil`
provider as Omarchy's DDC brightness integration.

Controls appear only when a bounded query returns a valid continuous value and
range. Unsupported controls stay absent. A display without usable controls is
listed with an explanation. Built-in laptop panels commonly need a backlight
interface instead; that interface is not included in this first slice. Enable
DDC/CI in the external monitor's own menu if available. The `ddcutil` executable
and access to its i2c device are required; Cuttlefish does not elevate privileges,
load kernel modules, or change device permissions. Provider failures appear in
the window. Omarchy normally supplies ddcutil; install it through your package
manager if it is missing.

## Display behavior

Choose **Display behavior** to configure a laptop and external displays on
Omarchy with Hyprland Lua. This works independently of DDC/CI. Cuttlefish
matches a screen by its full Hyprland description across connector changes.
Screens without a unique description are skipped.

For a desk monitor, choose **Extend**, its position relative to the laptop,
and **External only** under **Lid closed**. Set **Unknown displays** to
**Mirror** to present on projectors. The default preserves your existing
fallback rule. A saved mirror uses an independent output when Omarchy reloads
in clamshell mode. **System default** leaves lid handling to Omarchy.
**Suspend** asks systemd to suspend on lid close while that display is
connected. It needs a working lid switch and permission to suspend.

**Test layout** applies the selected display's preferred mode at 100% scale
for 20 seconds. Check that you can reach the launcher, dock and workspaces.
Choose **Keep layout** to confirm, or **Revert** to reload the saved config.
Closing the dialog or letting the timer expire also reverts. The test checks
the selected output in Hyprland and, under Qt Wayland, its visibility to
applications. To switch away from mirroring, open the lid first so the laptop
can stay active while the external display reconnects.

With **Remember this display on reconnect** checked, confirmation backs up
`~/.config/hypr/monitors.lua` beside the original as
`monitors.lua.bak.cuttlefish.<timestamp>` and appends or updates a marked
block. Your earlier rules remain in place. The Omarchy monitor panel can
override mode, scale and position. Lid and unknown-display choices take effect
only on save. Uncheck **Remember** for a temporary layout until the next
Hyprland reload. No Westfarthing background process is required.

Keep the generated block intact at the end of the file. If you edit it,
Cuttlefish stops before overwriting changes. To remove all saved display
behavior, remove the marked block or restore the appropriate backup, then
run `hyprctl reload` and `hyprctl configerrors`. The separate DDC profiles
below are unaffected.

## Draft, review, apply

1. Refresh, then edit the native numeric values. A maximum of 100 is not assumed.
   **Linked brightness (%)** sets the same percentage in every supported display's
   draft, scaling it to that monitor's maximum.
2. **Save draft** creates a new named profile without changing any monitor.
   **Load draft** replaces the draft with saved values; it never applies them.
3. **Review changes** lists each monitor, control, old value, target and maximum.
   Confirm to apply. Cancel or Escape leaves the draft untouched.
4. Refresh after applying to read the current hardware values.

Before writing, Cuttlefish rediscovers monitors and checks the reviewed values and
ranges. It saves a **Before last apply** profile before the first write. Each
changed control is then written and read back. Applying multiple controls is not
atomic: if a command fails, is cancelled, or loses its connection, earlier changes
may remain and the last command may have taken effect. The result reports the
verified count. Refresh to inspect the displays, load **Before last apply**, and
review it to restore those values manually. Starting another apply replaces that
single previous-values profile. No automatic rollback or automatic login/hotplug
apply is attempted.

Monitor identity combines the DRM connector and a SHA-256 hash of the validated
EDID. Profiles store no bus numbers. A changed bus can be rediscovered; a different
port or EDID requires a new profile. This intentionally favors explicit matching
when monitors have no unique serial. It cannot distinguish physically identical
monitors with identical EDIDs swapped onto the same connector. Hotplug events
invalidate the review and request a refresh without silently discarding the draft.
Connections and values are also checked before writes. An external program or
physical disconnect can still race the final hardware command.

## Storage and limitations

Profiles are JSON files in `~/.local/share/westfarthing/cuttlefish/` (or the XDG data
location). New saves use unique filenames; duplicate display names are allowed.
`previous.json` contains the pre-apply values. The GUI lists up to 100 valid profiles.
Schema 1 accepts 1–16 monitors and only brightness (`10`), contrast (`12`), and
volume (`62`) values. Profiles are limited to 64 KiB. The headless validator never
contacts hardware:

```sh
westfarthing monitor-profile-check --json -- /path/to/profile.json
```

It emits `valid` and `error`, returning 0 for valid, 1 for invalid/unreadable, and
2 for an incorrect argument count. Validation checks the format; applying still
requires the connected monitors and their reported ranges.

Provider commands run off the GUI thread with a 20-second per-command limit and
64-KiB output bound. Cancel stops the current command and subsequent writes. Close
is blocked while work is in progress. Refresh/close/profile load ask before
discarding a modified draft. Hardware reads happen on refresh/apply, not on a
polling timer. A lost Hyprland event connection is retried with backoff.

Input selection, monitor power, color temperature, rotation, laptop backlight,
automatic profiles and non-continuous/vendor-specific VCP controls remain future
work. These are not silently approximated with software dimming or compositor
configuration changes. The current laptop's panel was found as an invalid DDC
display; hardware writes were not tested on it. Tests use simulated monitors for
successful writes, rejection, cancellation, changed values, hotplug, bus changes,
profile recovery, and actual QML review interaction.

| Shortcut | Action |
| --- | --- |
| Ctrl+R | Refresh (confirm discarding modified draft) |
| Ctrl+Return | Review changes |
| Ctrl+W / Ctrl+Q | Close |
| F1 / Ctrl+? | Help |

The provider's [documented getvcp output](https://www.ddcutil.com/command_getvcp/)
defines the continuous current/maximum values parsed by Cuttlefish.
