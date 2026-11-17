# WHAT Desktop

Enable **Modules > WHAT Desktop** to open its canvas immediately. The same actions
are available from WHAT's system tray menu. The module starts disabled. **Open
Desktop with WHAT** is a separate opt-in setting.

This is the ChuffHUD canvas integrated into WHAT. It uses WHAT's existing program,
icon, startup registration and tray menu. Closing the canvas leaves WHAT running.
Disabling the module closes the canvas and retains its saved profiles.

## Canvas and widgets

- Right-click the canvas or use **+** to add a widget.
- Use **Edit / Done** in the right panel to unlock or lock the layout. Profiles
  always open in Use mode. Hold Control for temporary editing; typing in a text
  field does not unlock the layout. Collapse widgets from their title bars.
- In Edit mode, drag and resize widgets. Holding a widget
  or its resize handle near a canvas edge pans the board, including at different
  zoom levels. Moving away from the edge or releasing stops panning.
- Shift-drag or middle-drag to pan, including over widgets. Ctrl+wheel zooms;
  ordinary scrolling remains available inside widgets. Fit the board, tidy its
  layout in Edit mode and undo the last tidy operation.
- Configure widgets in the inspector, including titles, icons and icon colours.
  **Use app accent** restores a widget's default icon colour.
- Add one Home marker per grid and any number of jump links. The sidebar's
  Home button follows that marker; moving it also moves its destination. Both
  navigation widgets support automatic widths and icon-only presentation.
- Use the Profiles widget or right-panel Profiles button to switch layouts.
  Create, duplicate, rename, delete or select a default in Manage Profiles.
  Each profile retains board, appearance, navigation and widget settings.
- A WHAT window above Desktop lights the grid around its footprint, even without
  keyboard focus. The glow follows
  window movement without a background polling timer.
- Configure grid spacing, colours, opacity, glow and zoom behaviour in the board
  inspector. The settings inspector controls accent, sidebar transparency, menu
  animations and navigation speed.
- The Performance widget measures the canvas's frame rate. It deliberately asks
  for continuous frames while visible; pause it when not measuring performance.

The original animated widget placement, profile transitions, Home navigation,
menus, inspectors and grid feedback are retained. The standalone ChuffHUD Home
Assistant widget had already been removed and is not part of this module.

| Shortcut | Action |
| --- | --- |
| Edit / Done button | Unlock / lock layout |
| Hold Control | Temporarily unlock layout |
| Shift-drag / middle-drag | Pan |
| Ctrl+wheel | Zoom |
| Ctrl+Shift+A | Add a widget |
| Ctrl+0 | Fit the board |
| Ctrl+I | Toggle the widget inspector |
| Escape | Cancel link selection |

## Window and storage

The default view fills the screen's work area, stays with the desktop behind
other applications and has its own taskbar entry. Its taskbar button brings it
forward for editing; switching to another app returns it to the desktop. Show
Desktop keeps the canvas available. It does not replace or reparent Explorer.
Choose **Open in a Normal Window** for a resizable window. The tray menu
also provides direct windowed, minimise and close actions.

The module settings display the absolute profile folder. It is `desktop/` inside
the current WHAT data folder, containing `global.yaml`, `profiles/` and
`widgets.ini`. WHAT's full configuration export includes **all Desktop profiles**,
current/default selection and collapsed/expanded widget state in its single YAML
file. Import validates and stages the layouts before replacing the existing data;
a local `desktop.before-import-*` folder retains the previous profiles.

For sharing one layout, use **Export Profile** to create a `.whatdesktop` file.
It contains only that Desktop layout and appearance settings. **Import Profile**
adds a new profile; a name collision receives a numeric suffix instead of
replacing your existing layout. Imported profiles do not switch the current grid
until you select them.

The canvas, rendering resources and asynchronous profile writer are created on
opening and released on closing or disabling the module. Minimise pauses visible
widget sampling. Startup does not load the canvas unless both module enablement
and automatic opening are selected.

## Desktop shortcuts

On **Taskbar**, choose **Add Desktop System Tray Icon** or **Add Desktop App Icon**.
Each starts with a grid icon. Expand its settings to choose **On Click**:
bring Desktop to front, show/hide (minimise and restore), minimise, edit its layout,
or close Desktop without quitting WHAT. Bringing it forward restores the existing
canvas and does not reset its layout or window size.

Choose a sensor or custom image as artwork, or restore the grid. Artwork and
click action are independent. Desktop shortcuts disappear while the module is
disabled, retain their settings, and return when it is enabled. WHAT's full
configuration backup includes these shortcuts, sensor icons, and both main icons.

## Bundled icons and validation

The Material Design Icons catalogue preserves ChuffHUD's filtered icons, search
terms and licence notices. Its exact source versions and integrity are recorded
in `qml/desktop/mdi/provenance.json`. Distribution notices are in `licenses/mdi/`.

Maintainers can refresh the catalogue against Home Assistant's current stable
frontend using `python scripts/desktop_icons/update_mdi.py`, or supply
`--ha-version 2026.11.1` to reproduce that release. The importer verifies the npm
archive integrity, filters brand icons and preserves the previous catalogue on
validation failure. Review and commit the result before building a release;
release builds use the committed catalogue without changing source files.

The original canvas, profile, icon, border and GPU grid/menu regression suites run
alongside lifecycle tests for module enablement, closing without quitting WHAT,
profile persistence and error reporting. Build-All and GitHub's release build
both run these through `Test-ReleaseRuntime.ps1` on the native target. ARM64 is
compiled and packaged; runtime tests still require a native ARM64 machine.
