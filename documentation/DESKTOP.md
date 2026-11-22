# WHAT Desktop

Enable **Modules > WHAT Desktop** to open its canvas immediately. The same actions
are available from WHAT's system tray menu. The module starts disabled. **Open
Desktop with WHAT** is a separate opt-in setting.

This is the ChuffHUD canvas integrated into WHAT. It uses WHAT's existing program,
icon, startup registration and tray menu. Closing the canvas leaves WHAT running.
Disabling the module closes the canvas and retains its saved profiles.

## Canvas and widgets

- Right-click the canvas or use **+** to add a widget. Expand a category to
  browse its widgets, or type a widget or category name to reveal matches
  across the list. Clearing the search restores the categories you had open.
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
  keyboard focus. Its glow follows the window and uses the same radius as a
  widget. Both scale with grid spacing and board zoom.
- Configure grid spacing, colours, opacity and zoom behaviour in the board
  inspector. The canvas background defaults to 60% opacity. Choose **Set to default**
  under **Background** to apply it to an existing profile. The settings inspector
  controls accent, sidebar transparency, menu animations and navigation speed.
- The Performance widget measures the canvas's frame rate. It deliberately asks
  for continuous frames while visible; pause it when not measuring performance.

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

## Home Assistant widgets

You can also open **Sensors > Home Assistant**, choose a home and select an
entity to try its controls. **Add to WHAT Desktop** adds that entity to the
current Desktop profile with its installation already selected.

1. Pair the PC with each Home Assistant installation you want to use. **Control shared entities** is the default. It lets the PC use supported controls for that home’s current and future entities, including locks and scripts. Choose **View only** for a monitoring screen or choose individual controls for a restricted PC.
2. In WHAT Desktop, choose **Edit > + > Home Assistant entity**. Select a home, then search by name, entity ID, device or area. Choose an entity once and select **Done**. Its tile follows that entity’s live state, capabilities and permissions.
3. For example, selecting `climate.air_con` gives you its available HVAC modes, temperature limits, fan speeds and presets. A thermostat with separate heating and cooling targets gets two setpoints. Selecting a light gives you brightness, colour, colour temperature and effects when supported. Any shared entity can be selected, including a custom integration’s sensor.
4. To design your own control, choose a widget such as Button or Slider. You can bind its display and action separately. For example, a button can run a heating script and show a room temperature.

To change which entities a PC can see or operate, open **Settings > Devices & services > WHAT > Configure > Shared entities** for that PC in the relevant home. Existing pairings with saved restrictions keep them when you update. Pairings that have never had Desktop sharing configured use the default.

Leave the search empty to browse entities. Choose an area or entity type to narrow
the list, or type parts of the entity name, ID, device, area or integration in any
order. For example, `kitchen ceiling` finds a light named Ceiling in the Kitchen.
Press **Down** from the search box to move through results and **Enter** to select.

Two installations can both have a `light.kitchen`. Each binding keeps its installation.
New widget pickers start on your default home, even when it is offline. WHAT uses the
first installation you added until you choose another under **Settings > Home Assistant Installations > Default Home**.
You can choose a different home for an individual widget. Changing
the default leaves saved widgets on the homes you selected for them.
If one home goes offline, widgets for the other continue to work. If connectivity is lost
after you press a button, check the target state before trying again.

Readings include values, indicators, gauges, recorded history, weather forecasts,
calendar events, to-do lists, images and camera snapshots. Legacy group widgets list members that the selected home lets that PC view. A history graph needs Home Assistant's recorder
to have history for that entity. Device controls depend on the features the entity exposes.

For a device or area action, an integration-specific action or an administrative operation,
save the exact action in the integration's options and enable it for that PC. To use a
blueprint, create its script or automation in Home Assistant first. For configuration screens,
the Home Assistant page widget opens the selected installation in the browser, where you
sign in as usual. [Home Assistant permission and action setup](https://github.com/Chuffnugget/what-integration/blob/main/documentation/DESKTOP.md)

When importing a shared desktop profile, choose which local installation corresponds
to each home, or leave it unassigned. Select each action again in the widget editor
before using it. For an automatic entity widget or a Light widget, selecting the entity again confirms the control target.
Shared profiles omit saved action arguments and installation-specific
registry IDs. A full WHAT configuration backup keeps the original bindings.

### Adding a widget type

Register its stable kind, picker label, icon, compatibility filter and view in
`qml/desktop/widgets/catalog.json`. The board, Add menu and property editor read
the same catalogue. Keep the kind when renaming a label so existing profiles
continue to load. Older builds that support the catalogue preserve unfamiliar
widget kinds and show a placeholder.

Home Assistant tile bodies live in `widgets/homeassistant/readings`,
`controls` and `details` under `qml/desktop`. Use the shared entity editor and
subscription component where possible. Add new QML files to the desktop QML
module's CMake file. For new data or operations, extend the integration's
capabilities and the C++ `DesktopHomeAssistant` interface as needed. Each widget
receives its data through the selected installation's existing connection.

## Window and storage

The default view fills the screen's work area behind other applications. Click
**Desktop** in WHAT's sidebar to bring the canvas forward. Switching to another
app returns the canvas to the desktop. Choose **Open in a Normal Window** for a
resizable window. Both views share WHAT's taskbar presence. You can add a
dedicated Desktop shortcut on WHAT's **Taskbar** page. The tray menu also
provides windowed, minimise and close actions.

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
