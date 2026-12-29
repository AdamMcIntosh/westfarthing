# Bowerbird — Desktop Settings

![Bowerbird theme and desktop preview](desktop-settings.png)

Open **Bowerbird — Desktop Settings** from the app launcher, the Westfarthing
tray, or `westfarthing --settings`. It configures the **whole Omarchy desktop**.
The UI follows Omarchy's current theme; the palette preview is separate.

Bowerbird has five pages: Theme, Desktop, Default apps, Applications, and Profiles.
Changing a control prepares a draft. **Review changes…** shows the proposed
changes; confirmation applies them. Cancel leaves the desktop unchanged. Saving
a theme, profile, or custom launcher writes that item immediately, as labeled.

## 1. Theme editor

Load a stock or user theme, edit its HEX palette and light/dark mode, and inspect
the sample desktop. **Save as new theme…** creates
`~/.config/omarchy/themes/bowerbird-NAME/`; it never overwrites an existing theme.
Use lowercase letters, numbers, and hyphens in names. Save another named copy
when you want a new revision.

The copy includes `colors.toml` and up to four supported static wallpapers from
the source theme (JPG, JPEG, PNG, WebP; 32 MiB per file and 64 MiB total). Symlinked
wallpapers, videos, and application-specific configuration overrides are not
copied. Omarchy generates application colors from the palette when it is applied.
A theme without a copied wallpaper uses Omarchy's fallback background. The sample
preview is illustrative; it does not render every application or wallpaper.

Applying uses `omarchy theme set`. Omarchy may refresh apps, run installed theme
hooks, and finish some application retinting asynchronously. Some apps require
reopening. Bowerbird never modifies `/usr/share/omarchy/themes`.

## 2. Desktop controls

Read the current settings, then edit:

- Installed monospace font and global text size (9–20).
- Theme, sharp, or rounded window corners.
- Uniform inner/outer gaps (0–100) and border width (0–10).
- Omarchy's remove-gaps toggle.
- Bar position (top/bottom/left/right) and background (opaque/glassy/none).

Fonts, text size, corners, the gap toggle, and the bar use Omarchy commands.
Custom gap sizes and border width use a marked Bowerbird section in
`~/.config/hypr/looknfeel.lua`. Existing content outside that section is retained.
Bowerbird runs `hyprctl reload` and checks `hyprctl configerrors` after writing.
Symlinked looknfeel files, malformed managed sections, existing configuration
errors, and nonuniform per-edge gaps require manual resolution. Turn off
**Remove gaps** before editing geometry or the Files shortcut.

This adapter targets the installed Omarchy Lua configuration and its supported
commands. A missing command, unavailable compositor, or unsupported value is
reported, not silently replaced by a default. Other Hyprland customizations and
bar-widget arrangement are outside the first version.

## Default applications and installation

Select a folder explorer, browser, terminal, editor, PDF viewer, MP4 player, and
PNG viewer. MIME-role lists include other installed desktop entries advertising
that type. Browser, terminal, and editor choices use supported Omarchy adapters.
Applications must be installed before defaults are applied.

**Install…** opens a terminal running `omarchy pkg add` for a supported package.
The terminal handles authentication and progress. Refresh the app list afterward.
Installation is separate from applying a profile; restore never uninstalls an app.
There is no automatic AUR/download installer. Strata installed from its standalone
release is supported when its `strata` executable is on PATH; Bowerbird does not
supply an installer for that release. Missing entries without a known repository
package have no Install button.

Folder defaults set `inode/directory`. The optional **Use the folder explorer for
Super+Shift+F** control replaces that binding with `xdg-open ~`, which follows the
MIME choice. Turning it off removes Bowerbird's binding on reload. This overrides
any existing binding on that chord while enabled. Other Omarchy commands that
explicitly launch Folio are unchanged, and file-selection portals are separate.

Lynx continues to use its Westfarthing-specific Strata provider. Selecting a desktop
folder default does not reconfigure Lynx or the desktop file-selection portal.

PDF, video, and image controls cover `application/pdf`, `video/mp4`, and `image/png`
respectively—not every related format. Browser/terminal/editor changes follow
Omarchy's normal configuration behavior. Unsupported/unset current defaults must
be resolved before Bowerbird manages that role, so a previous choice can be restored.

## Applications in the launcher

Search installed desktop entries, then check **Show** to include an entry or
uncheck it to hide it. **Review changes…** applies visibility along with other
pending settings. Hiding is not uninstalling.

Bowerbird writes a user-level `.desktop` override in
`~/.local/share/applications`; package-owned files stay untouched. Restore removes
an override it created or restores the prior user entry. Overrides retain a copy
of the original entry, so later package changes to that entry can be shadowed;
remove an unwanted override manually to return to the package's current entry.

Internal Westfarthing suite, Firefly, and Strata-provider entries stay hidden.
Desktop-specific restrictions and missing executable dependencies can still
prevent other entries from appearing. Reopen the launcher after applying changes.

**Add shortcut…** takes a name, installed executable, optional arguments, and a
terminal flag. Arguments with spaces use double quotes. It creates a uniquely
named user desktop entry and does not execute it. Shell pipelines, redirection,
and variable expansion are not interpreted by the shortcut builder. Hide a custom
entry through the same list.

For entries owned by a configured `pacman` repository package, **Keep installed**
marks that package for post-update preservation (distinct from **Show**, which only
controls `~/.local/share/applications` visibility). **Remove and stop protecting…**
unpins the package and any matching default-app protection rule first, then opens
`omarchy pkg drop` in a terminal so intentional removals are never reinstalled.

## Preserving desktop choices across Omarchy updates

Enable **Preserve my desktop choices across updates** on **Default apps** and pin
individual default-application roles (**Keep across updates**), the `Super+Shift+F`
folder shortcut (**Keep shortcut across updates**), or repository packages on
**Applications** (**Keep installed**). Review and apply to activate the policy at
`~/.local/share/westfarthing/bowerbird/preservation.json`.

When enabled, Bowerbird installs managed triggers:

- `~/.config/omarchy/hooks/post-update.d/westfarthing-preserve` and
  `post-boot.d/westfarthing-preserve` (closing inherited lock file descriptors and
  enqueueing deferred reconciliation without touching active update steps).
- `~/.config/systemd/user/westfarthing-preserve.path` and
  `westfarthing-preserve.service` (`inotify` watch on `/var/lib/pacman/local` and
  `~/.local/state/omarchy/migrations` for updates run outside `omarchy update`).
- An automatic cursor check whenever Bowerbird opens.

Reconciliation waits until `omarchy-update.lock`, `/var/lib/pacman/db.lck`, and
active `omarchy-update*` / `omarchy-migrate` / `pacman` processes have completely
exited. It reconciles only explicitly pinned choices—leaving unpinned settings and
replacement applications installed by Omarchy untouched:

1. **User-space defaults and `Super+Shift+F`:** Restored automatically without a
   password prompt once the target application binary and `.desktop` entry are
   verified available.
2. **Removed repository packages:** Verified against `pacman` sync metadata,
   declared conflicts, and shared file ownership (such as
   `/usr/share/dbus-1/services/org.freedesktop.FileManager1.service`) without ever
   forcing `--overwrite` or `--nodeps`. Clean missing packages send a desktop
   notification and surface a **Reinstall in terminal…** action; package conflicts
   keep the working replacement default active and offer an explicit user-confirmed
   terminal replacement or policy update in the **Update preservation report**.
3. **Not a data backup:** Reinstalling a package restores the application binary,
   not deleted user files or application profile data.

Validate a preservation policy or run reconciliation from the CLI:

```sh
westfarthing settings-preserve-check --json -- /path/to/preservation.json
westfarthing settings-reconcile --dry-run --json
westfarthing settings-reconcile --install-missing
```

## 3. Configuration profiles

Profiles are versioned JSON data under
`~/.local/share/westfarthing/bowerbird/profiles/` (respecting XDG_DATA_HOME for the
Westfarthing store). They contain:

- Theme name and a palette snapshot.
- The supported desktop and default-application settings.
- Launcher visibility by desktop-entry ID.
- Optional update-preservation pins (`schema: 2`; `schema: 1` profiles remain
  fully supported, and loading a `schema: 2` profile stages its protection pins
  into the draft for review before applying).

**Save profile…** saves the draft, including unapplied edits. Existing names are
never overwritten. **Duplicate…** copies a saved profile under a new name.
**Load profile** prepares a draft against current desktop state; review is still
required. Delete removes only the saved profile, not its theme or settings.

### Portable files (schema 3)

On **Profiles**, select what **Save profile…** should include:

- **Wallpaper files** (on by default): the selected theme's supported backgrounds,
  user backgrounds in `~/.config/omarchy/backgrounds/<theme>/`, and the active
  background when saving the current theme. PNG, JPEG, WebP, BMP, AVIF, GIF, MP4,
  and WebM files are supported. The active background is dereferenced once and
  copied as file data; ordinary symlinked bundle sources are rejected.
- **Launcher and keyboard shortcuts** (on by default): user `.desktop` files from
  the applications directory (including Bowerbird custom entries and visibility
  overrides, excluding Westfarthing's own tool launchers), and
  `~/.config/hypr/bindings.lua` / `bindings.conf` when present. External scripts,
  icons, executables, and files sourced by those bindings are not bundled.
- **WoW settings and addons**: choose the actual game-version folder, such as
  `_retail_` or `_classic_`, and enable the checkbox. Both `WTF` and `Interface`
  trees are copied, including account/character settings, saved addon variables,
  macros, keybindings, and addon files. Choose a version per profile; this does
  not copy the game, launcher, Wine prefix, Cache, or Screenshots. The chosen WoW
  path is session-local and is never embedded as a restore destination in an
  exported profile. Close WoW before saving or restoring.

Profiles with files use schema 3. Schemas 1 and 2 remain supported; a profile with
no captured files keeps the older settings-only format. Schema-3 metadata is
limited to 8 MiB, 20,000 files, 256 MiB per file, and 2 GiB total payload. Exceeding
limits, unreadable files, symlinks, special files, or files changing during a read
fail the save instead of silently producing an incomplete bundle. File work runs
on a background thread. SHA-256 and byte counts detect damaged payloads; they do
not establish that imported shortcuts or addons are trustworthy.

**Import…** validates the JSON and every payload file and copies them into the
local profile store without applying anything. A name collision gets a new import
suffix. **Export…** creates a new folder containing `profile.json` and
`profile.files/` for bundled profiles; move or share that **whole folder**. Pick
its `profile.json` when importing. Legacy profiles export as a single JSON file.
Local payloads live beside `<name>.json` in `<name>.files/`. Duplicate copies the
payload; deleting a profile removes its own payload without removing live files
or restore backups. Payload files and profile metadata are owner-readable only.
Exported WoW bundles can contain account names and private addon data.

### Restoring bundled files

**Load profile** still stages desktop settings for the existing review/apply
workflow. **Restore bundled files…** is a separate reviewed operation for the
selected profile. Choose the destination WoW version folder first when a bundle
contains WoW data. The preview lists every file that would be created or replaced.
Confirm that the shortcuts/addons are trusted and WoW is closed before proceeding.
Hyprland may automatically reload changed binding files, which can execute their
contents. Launchers and addons can execute commands when used.

Existing destination files are backed up before any replacement. Files not listed
in the bundle are retained; restoration is a merge, not a clean reinstall or
removal of newer addons. Each file is replaced atomically, but the entire desktop
is not one atomic transaction. Source corruption, target symlinks, or unexpected
changes since preview block the operation. A partial failure retains a recovery
journal and blocks further file restores until undone.

**Undo file restore…** restores the previous contents and removes files created
by the last file restore. Unexpected edits after restoration block undo rather
than being overwritten. Older backup folders and their journals remain under
`bowerbird/file-backups/` for manual recovery. This file undo is separate from
**Restore previous…**, which handles desktop settings.

Wallpapers are restored to `~/.config/omarchy/backgrounds/<saved-theme>/`.
Select that theme/background afterward; the app does not silently switch it.
If **Load profile** created a fallback theme, restoring that profile's files in
the same session targets the fallback theme instead. Load the profile first when
the original theme no longer exists. Restart WoW after restoring;
reload Hyprland bindings if the compositor has not already done so.

Profiles still require referenced fonts, applications, and external shortcut
programs on the destination machine. If the original theme is missing or its
palette changed, loading creates a fresh user theme from the saved palette and
does not overwrite the original.

Check an exported profile without opening a GUI:

```sh
westfarthing settings-check --json -- /path/to/profile.json
```

Exit 0 means the data is valid, 1 means invalid/unreadable, and 2 means invalid
CLI usage. Validation does not certify that all referenced apps are installed.

## Restore and conflicts

Restore records are limited to 1 MiB. Oversized changes are rejected before any
desktop mutation; split a large launcher batch into smaller applies.

Before applying, Bowerbird saves one persistent restore point at
`~/.local/share/westfarthing/bowerbird/restore.json`. A successful later apply
replaces the previous restore point. Restore covers supported values and exact
prior contents of the managed Hyprland file and changed launcher overrides.
Font/default-app commands may normalize their configuration files; restore is
semantic rather than a byte-for-byte backup of every file those commands touch.

Apply is sequential, not an atomic desktop-wide transaction. A failure stops
further changes and retains the restore point. **Restore previous…** reviews and
restores it. An interrupted operation can be recovered when current values match
its recorded before/after states. Unexpected external changes block restoration
instead of being overwritten. The JSON restore file remains available for manual
recovery if a provider is unavailable or the state cannot be verified.

Saving profiles and applying settings use bounded background work. Do not start
another desktop customization tool during an apply. Theme hooks, privileged app
policy updates, and arbitrary external processes are not a full-system snapshot
and cannot be rolled back by Bowerbird.

## Keyboard and verification

| Shortcut | Action |
| --- | --- |
| Ctrl+1 … Ctrl+5 | Select Theme, Desktop, Default apps, Applications, Profiles |
| Ctrl+S | Save a new theme |
| Ctrl+N | Add a shortcut on Applications; save a profile on Profiles; otherwise save a theme |
| Ctrl+W / Ctrl+Q | Close, with protection for unsaved edits |
| F1 / Ctrl+? | Help |

`bin/test` exercises palette validation, theme copying, conflict checks, partial
apply/restore, managed geometry, launcher visibility/escaping, profile round trips,
and the real QML window with fake desktop providers and temporary directories.
Live previews read the desktop; tests do not change the user's theme or defaults.

The launcher format follows the
[freedesktop Desktop Entry specification](https://specifications.freedesktop.org/desktop-entry/1.4/exec-variables.html).
