![Westfarthing toolbox](docs/toolbox.png)

# Westfarthing

**[Website & 30-Tool Explorer](https://adammcintosh.github.io/westfarthing/)** · **[Omarchy Plugin Marketplace](https://plugins.omarchy.org/plugin.html?id=westfarthing.bar)** · **[Release v1.0.0](https://github.com/AdamMcIntosh/westfarthing/releases/tag/v1.0.0)**

A 30-tool desktop utility suite for Omarchy on Hyprland/Wayland, built in C++
and Qt Quick. Tools open directly from the app launcher (each with its own
bespoke vector icon), **Magpie** command palette, or the native Omarchy bar
widget (`westfarthing.bar`), which also provides **Owl** keep-awake controls
with zero idle overhead. No dashboard opens at startup. English, Danish, and
Arabic (RTL) are included, with live Omarchy theme and language switching.

## Screenshots

| Native Omarchy Bar Widget (`westfarthing.bar`) | Bowerbird — Desktop Settings |
| --- | --- |
| ![Westfarthing bar widget](docs/bar-widget.png) | ![Bowerbird desktop settings](docs/desktop-settings.png) |
| **Chameleon — Color Picker** | **Raccoon — Clipboard Tools** |
| ![Chameleon color picker](docs/colors.png) | ![Raccoon clipboard tools](docs/clipboard.png) |
| **Otter — Bulk Rename** | **Pufferfish — Image Resizer** |
| ![Otter bulk rename](docs/rename.png) | ![Pufferfish image resizer](docs/resize.png) |

## Tools

| Name | What it does | Provider |
| --- | --- | --- |
| **Albatross** | Shares keyboard and mouse across LAN computers over encrypted DTLS with pinned SHA-256 fingerprints | `lan-mouse`; [cross-computer input guide](docs/cross-computer-input.md) |
| **Jerboa** | Relocates and locates the pointer across monitors and manages Hyprland cursor policy | Hyprland; [mouse utilities guide](docs/mouse-utilities.md) |
| **Magpie** | Searches and runs Westfarthing tools, desktop actions, quick math, and HEX color lookups | Shared action registry + Omarchy menu; [command palette guide](docs/command-palette.md) |
| **Dragonfly** | Annotates and zooms frozen images or experimental live screen shares in a presentation window | Qt Multimedia + ScreenCast portal; [presentation guide](docs/presentation-tools.md) |
| **Hummingbird** | Cropped frozen images and experimental live screen previews | Qt Multimedia + ScreenCast portal; [crop preview guide](docs/crop-preview.md) |
| **Mantis** | Measures screenshot/image pixel dimensions with zoom | Screenshot portal; [screen ruler guide](docs/screen-ruler.md) |
| **Lark** | Finds accents, copies characters and shows Compose hints | Wayland clipboard; [accent picker guide](docs/accent-picker.md) |
| **Wren** | Saves and tests desktop keyboard profiles with timed revert | Hyprland + XKB; [keyboard guide](docs/keyboard-manager.md) |
| **Porcupine** | Reviews window pinning, unpinning and previous-state restore | Hyprland; [pinning guide](docs/window-pinning.md) |
| **Swift** | Switches between windows of the same application | Hyprland; [window switching guide](docs/window-switcher.md) |
| **Hermit Crab** | Designs saved window zones with reviewed placement and restore | Hyprland; [window layout guide](docs/window-layouts.md) |
| **Squirrel** | Saves app groups, reuses windows and reviews workspace placement | Omarchy + Hyprland; [workspace guide](docs/workspace-profiles.md) |
| **Cuttlefish** | Laptop display layouts, lid behavior, DDC brightness, contrast, volume and saved monitor profiles | Native, reviewed changes; [monitor guide](docs/monitor-profiles.md) |
| **Woodpecker** | Inspects Windows .reg files with a tree, validation, and snapshot export | Native, read-only; [registry guide](docs/registry-preview.md) |
| **Moth** | Schedules light/dark theme switches with a temporary pause | Omarchy + user systemd timer; [schedule guide](docs/theme-scheduler.md) |
| **Badger** | Reviews and edits hosts mappings with authenticated saves, backups, and restore | Native; [hosts guide](docs/hosts-editor.md) |
| **Gecko** | Launches apps or terminals with saved environment-variable profiles | Native; [profile guide](docs/environment-profiles.md) |
| **Bowerbird** | Desktop themes, settings, default apps, launcher visibility, portable profiles with wallpapers, shortcuts and WoW settings/addons, and post-update desktop choice preservation | Omarchy + native editor; [settings guide](docs/desktop-settings.md) |
| **Fox** | Suggests installed commands and packages for missing terminal commands | Optional Bash hook + pacman; [setup and usage](docs/command-helper.md) |
| **Owl** | Keeps the desktop awake for 30 minutes, 1 hour, 2 hours, or indefinitely | Westfarthing idle inhibitor + `westfarthing.bar`; [keep-awake guide](docs/keep-awake.md) |
| **Lynx** | Quick file previews, selection navigation, and Strata or Folio browsing | Sushi + Strata / Folio; [preview guide](docs/quick-preview.md) |
| **Chameleon** | Picks colors, copies HEX/RGB/HSL, and saves history and named palettes | Native workspace + hyprpicker; [color guide](docs/color-picker.md) |
| **Raven** | Extracts text via OCR with language checks, editable preview, and region capture | Native workspace + Omarchy capture + Tesseract; [OCR guide](docs/text-extractor.md) |
| **Meerkat** | Inspects live Hyprland bindings, Grab & Move drag controls, zoom, and app manifests | Native workspace + Omarchy bindings menu; [shortcut guide](docs/shortcut-guide.md) |
| **Firefly** | Opens the application drawer | Omarchy shell (`westfarthing.firefly`) |
| **Otter** | Previews and applies bulk file renames with recoverable undo | Westfarthing; [bulk rename guide](docs/bulk-rename.md) |
| **Falcon** | Shows processes using a file or folder | Westfarthing; [inspector guide](docs/file-inspector.md) |
| **Beaver** | Creates files and folders from reusable templates | Native; [template format](docs/file-templates.md) |
| **Raccoon** | Previews local clipboard text conversions and copies results | Native; [clipboard guide](docs/clipboard-tools.md) |
| **Pufferfish** | Resizes image copies with fit/crop previews and batch export | Westfarthing; [image resizer guide](docs/image-resizer.md) |

Tools use animal names; Westfarthing remains the suite name. Functional descriptions appear alongside
names in the menu and are translated; names keep their original spelling.
See the [naming policy and references](docs/naming.md). Each tool's guide under
`docs/` documents its exact supported scope, shortcuts, headless commands, and
Wayland/provider constraints.

## Requirements

Build dependencies: a C++17 compiler, CMake, Make, Qt 6 base (including Widgets,
D-Bus, and Test), declarative/Quick Controls 2, SVG and Wayland support, D-Bus
utilities, and a font such as DejaVu. The supported desktop is Omarchy on
Hyprland/Wayland; automated tests also run offscreen.

The Arch packages used by CI are:

```sh
sudo pacman -S --needed base-devel cmake dbus python python-gobject qt6-base qt6-declarative qt6-multimedia qt6-svg qt6-wayland ttf-dejavu
```

Default runtime setup includes **LibreOffice**, **mpv**, **Sushi**, and the
GStreamer codecs needed for media previews. Existing packages are reused; either
LibreOffice Fresh or Still is accepted. See the
[dependency setup guide](docs/dependencies.md) and the
[preview format audit](docs/preview-audit.md). This does not change file associations.

Desktop integrations additionally need the existing Omarchy commands and their
providers. `westfarthing tools --json` inspects all 30 tools along with live
Wayland, Hyprland, D-Bus, desktop-portal, PipeWire, user-systemd, and OCR
language-data readiness (`westfarthing list --json` remains stable for the four
original provider integrations). Albatross uses `lan-mouse` (`pacman -S lan-mouse`)
for live cross-computer input sharing; Lynx additionally needs Sushi and Strata (see the
[Strata integration guide](docs/strata-integration.md)). OCR language
data must be installed separately: Raven follows `OMARCHY_OCR_LANGS`, defaulting
to `eng`. Executable availability alone does not prove the desktop session is ready.

## Build and install

Clone the repository, then build and install:

```sh
git clone https://github.com/AdamMcIntosh/westfarthing.git
cd westfarthing
bin/setup-dependencies
bin/build
bin/test
cmake --install build --prefix ~/.local
```

Search the app launcher for **Westfarthing**, a tool name, or its function (for
example, **Pufferfish** or **Image Resizer**). Each listed tool has its own
bespoke vector SVG icon and opens directly. The app drawer is available from
the **Firefly** dock shortcut, `westfarthing.bar`, and the optional legacy tray,
so it cannot reopen itself from its own results. The suite entry itself is
hidden from the launcher.

[Westfarthing 1.0.0](https://github.com/AdamMcIntosh/westfarthing/releases/tag/v1.0.0)
includes the full 30-tool suite, unified studio UI, bespoke per-tool SVG icons,
and native `westfarthing.bar` and `westfarthing.firefly` Omarchy shell plugins.
The Omarchy package recipe is submitted in
[omarchy-pkgs PR #4986](https://github.com/omacom/omarchy-pkgs/pull/4986), pending
maintainer review and publication. It has built and passed its offscreen tests
in Omarchy's isolated x86_64 package builder; aarch64 validation is pending.
It is not yet available through Omarchy's package repositories.

The recipe lives in `omacom/omarchy-pkgs`, rather than this repository, and tracks
future GitHub releases automatically. Until it lands, CI continues installing
its bootstrap dependencies directly. Use the source installation above meanwhile.

### Strata selection actions

Westfarthing ships optional Strata menu actions for **Lynx**, **Otter**,
**Pufferfish**, **Falcon**, and **Beaver**. File tools receive the selected files;
Beaver receives one destination folder. Rename, resize, and template creation
still require preview and confirmation. You can also preselect Beaver's folder:

```sh
westfarthing --templates -- '/path/to/destination'
```

See the
[setup and removal guide](docs/strata-integration.md). Desktop defaults and
file-selection dialogs remain unchanged.

### Omarchy desktop integration

A `~/.local` build installs the `westfarthing` executable under `~/.local/bin`
and per-tool `.desktop` entries and bespoke `512×512` vector SVG icons under
`~/.local/share` without altering `~/.config/omarchy/plugins/` or your dock.
To opt in to installing the two Omarchy Quickshell plugins under
`~/.config/omarchy/plugins/` (preserving any existing plugin files) and pinning
Firefly once to the dock, run `~/.local/share/westfarthing/setup-desktop`:

- **Native bar widget (`westfarthing.bar`)** — provides a live **Owl**
  keep-awake indicator and minute countdown, right-click quick toggle,
  **Magpie** shortcut, and a categorized `PopupCard` launcher for all 29
  interactive tools with zero idle timers/processes and live theme,
  English/Danish/Arabic, and RTL support. Setup installs/updates the plugin
  without altering your bar layout uninvited; place it on your bar with:

  ```sh
  omarchy bar put westfarthing.bar --section right
  ```

  See the [bar widget guide](docs/bar-widget.md) for controls and placement.

- **Firefly app-drawer service (`westfarthing.firefly`)** — **Firefly** opens
  Omarchy's full app grid without filtering it to Westfarthing and keeps its
  own launcher entry hidden. Setup pins Firefly to the Omarchy dock once per
  user (`$XDG_STATE_HOME/westfarthing/firefly-dock-v1`), preserving existing
  pins, dock position, and any later unpinning, and enables
  `westfarthing.firefly` so opening the grid clears Omarchy's launch OSD and
  dock pulse immediately. To re-pin it manually:

  ```sh
  omarchy dock pin westfarthing-ost-in-edhil
  ```

- **Optional legacy system tray (`westfarthing --tray`)** — not needed when
  `westfarthing.bar` is on your bar. For tray-only setups, install the opt-in
  XDG autostart template (which stamps the installed binary path so
  `systemd-xdg-autostart-generator` finds `~/.local/bin/westfarthing`):

  ```sh
  install -Dm644 ~/.local/share/westfarthing/autostart/westfarthing.desktop \
    ~/.config/autostart/westfarthing.desktop
  ```

  Remove `~/.config/autostart/westfarthing.desktop` to disable login tray
  startup.

The submitted system package installs the executable under `/usr/bin` and
launchers, icons, and templates under `/usr/share`. Once published and
installed, remove any earlier `~/.local` build with
`xargs -d '\n' rm -- < build/install_manifest.txt` (if that manifest lists only
your `~/.local` install) so local files do not shadow the packaged version.

## Using the toolbox

Open `westfarthing.bar` on the Omarchy bar (or the optional `--tray` menu,
app launcher, or `westfarthing --palette`) to launch any tool or manage **Owl**.
Owl's duration controls (`30m`, `1h`, `2h`, `∞`) hold the desktop awake via
`org.freedesktop.ScreenSaver`, while manual lock and suspend continue to work
and Omarchy's own power/idle configuration stays untouched. Opening or closing
individual tool windows leaves Owl running.

You can also open Owl's standalone window directly with `westfarthing --window`
(`Space` toggles Owl, `?` shows shortcuts, `Q` quits and releases that window's
inhibitor; see the [keep-awake guide](docs/keep-awake.md)).

To inspect all 30 tools and live session readiness headlessly:

```sh
westfarthing tools
westfarthing tools --json
westfarthing list
westfarthing list --json
```

`westfarthing tools --json` reports all 30 tools, their categories
(`Clipboard & Text`, `Files`, `Windows`, `Input`, `Displays`,
`System & Settings`), headless subcommands, missing executables, and live
Wayland/Hyprland/D-Bus/portal/PipeWire/systemd/OCR checks.
`westfarthing list [--json]` preserves stable IDs and fields for the four
original provider integrations, and `org.westfarthing.Awake` remains stable for
compatibility. Every tool's CLI preview/check flags, keyboard shortcuts, and
safety guarantees are documented in its guide linked in the [Tools](#tools)
table above.

## Contributing

Bug reports, documentation improvements, translations, tests, and new tools are
welcome. Check the per-tool guides under `docs/` for current scope and Wayland
constraints. For a substantial new tool, discuss its scope in an issue first so
the provider choice and expected behavior are clear.

All current development goes directly to `dev`: commit and push there without
opening pull requests or creating feature branches. **Build and test** runs on
every push. Contributors without write access can send patches to
`@AdamMcIntosh` for review and application to `dev`. The protected release branch
`master` and its existing protections remain unchanged; releases are separate
from this development workflow.

### Development workflow

1. Clone the repository, or update your existing checkout. The upstream is
   [AdamMcIntosh/westfarthing](https://github.com/AdamMcIntosh/westfarthing).
2. Work on `dev`:

   ```sh
   git fetch origin
   git switch dev
   git pull --ff-only origin dev
   ```

3. Install the build dependencies above and run `bin/test` before changing code.
4. Implement one focused change, update documentation and translations, and add
   meaningful tests for new behavior or regressions.
5. Run the checks below. If you changed the UI, inspect the affected menu/window
   in dark and light themes, Danish, and Arabic.
6. Commit and push directly to `dev`. Describe the behavior and validation in
   your commit message; include screenshots in the documentation for visible
   changes. If you lack write access, provide a patch to the maintainer instead.
   Do not open a PR for `dev` during this development phase.

### Where to work

| Location | Responsibility |
| --- | --- |
| `src/utilities.{h,cpp}` | Utility registry, dependencies, asynchronous provider launches |
| `src/tray.{h,cpp}` | Tray actions, session status, and errors |
| `src/rename.{h,cpp}`, `src/Rename.qml` | Rename planning, journal/recovery, and preview window |
| `src/imageresizer.{h,cpp}`, `src/Resize.qml` | Image transforms, batch export, and preview window |
| `src/filepicker.h`, `src/portalfilepicker.*` | Abstract picker and desktop portal implementation |
| `src/backend.{h,cpp}` | Owl's idle inhibitor and timer |
| `src/Main.qml` | Owl's fallback window |
| `src/theme.*`, `src/translator.*` | Live theme and language handling |
| `src/i18n/*.json` | Translation catalogs |
| `tests/westfarthing_tests.cpp` | Backend, provider, catalog, CLI, and UI tests |
| `src/suiteregistry.{h,cpp}` | Full 30-tool catalog and live desktop-session readiness checks |
| `src/Wf*.qml` | Shared Westfarthing studio UI kit (top bar, cards, inputs, dialogs, help overlay) |
| `share/westfarthing.svg`, `share/icons/*.svg` | Bespoke `QtSvg`-safe Tokyo Night vector icons for the suite and all 29 tool launchers |
| `share/plugins/` | Native Omarchy Quickshell plugins (`westfarthing.bar`, `westfarthing.firefly`) |
| `docs/*.md` | Per-tool guides, capability boundaries, and setup notes |
| `tests/*_tests.cpp`, `tests/*.sh` | CTest unit, QML offscreen UI, CLI, and shell integration suites |
| `.github/workflows/test.yml` | Arch-based build and test CI |

Prefer existing Omarchy capabilities where they cover the intended behavior.
Keep provider execution separate from UI and from the idle inhibitor. Use
argument arrays, asynchronous processes, and explicit errors. Preserve stable
action IDs and existing user configuration. Do not modify packaged Omarchy files.
Name new tools according to the [naming policy](docs/naming.md), with a plain
functional description in the UI.

Every translatable UI string belongs in `tr()` or `qsTr()` and in `src/i18n/en.json`.
Update Danish and Arabic where possible; missing translations fall back to English.
Keep proper names unchanged, preserve `%1` placeholders, and support RTL layout.

### Validation

```sh
bin/test
bin/test -V
git diff --check
```

`bin/test` builds before running CTest. Tests use temporary files, fake providers,
and a private D-Bus service; they must not manipulate the user's files, clipboard,
processes, or desktop idle settings. New tests must be registered with CTest so
both `bin/test` and CI run them.

For QML changes:

```sh
/usr/lib/qt6/bin/qmllint --unqualified disable src/*.qml
omarchy agent look app -- ./build/westfarthing
omarchy agent look app --theme catppuccin-latte --language da -- ./build/westfarthing
omarchy agent look app --language ar -- ./build/westfarthing
```

The current Qt lint tool can report `layoutDirection` on `QQmlApplication` despite
it working at runtime; the window test checks actual loading and QML warnings.

To preview the actual tray menu without opening it on the desktop:

```sh
omarchy agent look app --out /tmp/westfarthing-tray.png -- ./build/westfarthing --tray-preview /tmp/westfarthing-tray.png
```

Use the same theme/language options for tray previews. Check the generated images
for clipping, overlap, readable colors, and translated descriptions. A native
tray host may render menus differently, so also verify on the live desktop when
changing tray interactions.

### Reporting bugs

Include the steps to reproduce, expected and actual behavior, Omarchy and Qt
versions, and relevant terminal output or screenshots. For a missing integration,
include `westfarthing list --json`. Remove private text and file paths from logs
and screenshots before sharing them. Do not include credentials.

## License

See [LICENSE](LICENSE). Third-party tools retain their own licenses.
