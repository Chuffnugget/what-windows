# WHAT Desktop

Enable **Modules > WHAT Desktop** to open its canvas immediately. The same actions
are available from WHAT's system tray menu. The module starts disabled. **Open
Desktop with WHAT** is a separate opt-in setting.

The **×** at the bottom of the Desktop sidebar saves and closes the canvas.
WHAT keeps running. Select **Desktop** in WHAT's main navigation to reopen it.

In **Modules > WHAT Desktop > Desktop monitor**, choose where the canvas opens.
Changing the selection moves the open canvas immediately. **Follow primary
monitor** tracks the Windows primary display. If a selected monitor disconnects,
the canvas moves to the primary display and returns when the monitor reconnects.
This preference is saved on the PC and applies to pinned and windowed canvases.

This is the ChuffHUD canvas integrated into WHAT. It uses WHAT's existing program,
icon, startup registration and tray menu. Closing the canvas leaves WHAT running.
Disabling the module closes the canvas and retains its saved profiles.

## Desktop hotkey

Press **Ctrl+Alt+D** from any app to bring WHAT Desktop forward on the selected
monitor. The hotkey works while WHAT is running and the module is enabled,
including when WHAT is in the system tray.

- **Pinned canvas** opens behind your apps and stays there when you click a widget.
  The hotkey or **WHAT Desktop > Bring Desktop to Front** in the tray menu
  temporarily raises the same canvas.
  Press the hotkey again or **Escape** to return to your previous app. Switching
  apps also sends the canvas back behind your windows.
- **Open in a Normal Window** gives you a resizable window. The hotkey brings it
  forward or minimises it if it already has focus.

To change the shortcut, type a combination such as `Ctrl+Shift+F8` in
**Modules > WHAT Desktop > Desktop hotkey**. Press **Enter** or select **Apply**.
Use **Ctrl**, **Alt** or **Meta** (the Windows key) with a letter, digit,
**F1** through **F24** or **Space**. You can add **Shift**. If WHAT rejects a
combination, it shows the error and keeps the previous setting. To disable the
hotkey, select **Clear** and then **Apply**.

## Canvas and widgets

- Right-click the canvas or use **+** to add a widget. Expand a category to
  browse its widgets, or type a widget or category name to reveal matches
  across the list. Clearing the search restores the categories you had open.
  Near an edge, WHAT moves the new widget inward and leaves room for the
  inspector. When the drop point is occupied, WHAT looks for a nearby gap
  in the visible grid before panning or zooming out.
- Use **Edit / Done** in the right panel to unlock or lock the layout. Profiles
  always open in Use mode. Hold Control for temporary editing; typing in a text
  field does not unlock the layout.
- Click a widget's title bar once to collapse it. Click again to restore its
  previous height. This works in both Use and Edit modes. The **⋯** button
  opens the widget menu. Home and jump shortcuts keep their navigation actions.
- In Edit mode, drag and resize widgets. Holding a widget
  or its resize handle near a canvas edge pans the board, including at different
  zoom levels. Moving away from the edge or releasing stops panning.
- Use the wheel or a touchpad to pan smoothly in either direction. Hold Shift
  and use a vertical wheel to pan sideways. Shift-drag and middle-drag move the
  board directly, including over widgets. Ctrl+wheel zooms around the pointer.
  You can pan or zoom while holding a widget or its resize handle. Your grip
  stays in place until the widget reaches a size limit or you release it.
  Scrollable lists inside widgets still scroll independently. In Edit mode
  you can also tidy a freeform layout and undo the last tidy operation.
- Configure widgets in the inspector, including titles, icons and icon colours.
  **Use app accent** restores a widget's default icon colour.
- Add one Home marker per grid and any number of jump links. The sidebar's
  Home button follows that marker; moving it also moves its destination. Both
  navigation widgets support automatic widths and icon-only presentation.
- Use the Profiles widget or right-panel Profiles button to switch layouts.
  Create, duplicate, rename, delete or select a default in Manage Profiles.
  Each profile retains board, appearance, navigation and widget settings.
  When you switch, WHAT checks your outgoing edits before opening the next
  layout. An invalid edit keeps the current layout open. WHAT saves the
  last selected profile in the background and retries failed writes on close.
  A forced shutdown before that save finishes can reopen the previous profile.
- A WHAT window above Desktop lights the grid around its footprint, even without
  keyboard focus. Its glow follows the window and uses the same radius as a
  widget. Both scale with grid spacing and board zoom.
- Configure grid spacing, colours, opacity and zoom behaviour in the board
  inspector. The canvas background defaults to 60% opacity. Choose **Set to default**
  under **Background** to apply it to an existing profile. The settings inspector
  controls accent, sidebar transparency, menu animations and navigation speed.
- In **Add widget → Desktop → Performance**, choose **Pin HUD** to keep the
  readout on screen while you navigate. Drag its header to move it. Closing the
  HUD leaves the widget in place. Pinning lasts for the current Desktop window.
- Leave the readout in **Passive** mode to check real navigation. **Last page
  move** retains the first-frame delay, peak interval and rendering times.
  When you switch again before the first move finishes, the readout follows
  the latest destination. A frame already rendering at the click is excluded.
  Animated jumps show average FPS and estimated missed refreshes. Profile
  loads and single-frame tab changes show latency in milliseconds.
  **Benchmark** starts fresh counters and requests continuous frames. **Stop**
  resumes passive measurement and keeps the counters. Pausing or hiding the
  readout stops its benchmark. **Reset** clears that readout's counters.
- FPS and frame time use frames submitted by the Desktop window. The display
  budget is 4.17 ms at 240 Hz. **Est. drops** counts missed refresh intervals
  during animations, scrolling, zoom and benchmarks. It excludes idle time
  and background loading waits. It cannot detect frames discarded by the
  Windows compositor or monitor.
- **Frame times** shows the most recent 256 active intervals. Each bar shows
  the peak of up to eight intervals. Newer samples are on the right. The line
  marks the budget and amber bars indicate a delay of at least 1.5 times the
  budget. P95 and P99 are the times within which 95% and 99% of those frames
  arrived. The history stays visible after a gesture. Enlarge a compact
  widget or choose **Pin HUD** to see the graph. A CPU or GPU hint indicates
  that its average exceeded the display budget. Other stalls may come from
  application work, scheduling or presentation.
- **CPU ms** measures elapsed time from scene synchronization through recording
  rendering commands. It excludes application logic before synchronization.
  **GPU ms** uses the latest completed GPU samples, which may be a few frames
  behind. A dash means no measurement is available. An idle canvas can show
  zero FPS.

| Shortcut | Action |
| --- | --- |
| Ctrl+Alt+D (default) | Bring Desktop forward or send it back |
| Edit / Done button | Unlock / lock layout |
| Hold Control | Temporarily unlock a freeform layout |
| Shift-drag / middle-drag | Pan |
| Wheel / touchpad | Pan vertically or horizontally |
| Shift+vertical wheel | Pan horizontally |
| Ctrl+wheel | Zoom |
| Ctrl+Shift+A | Add a widget |
| Ctrl+0 | Fit a freeform board or reset the current dashboard page and bring added widgets into view |
| Ctrl+I | Toggle the widget inspector on a freeform board or edit the full YAML on an imported dashboard |
| Escape | Cancel link selection or return a raised canvas to the desktop |

### Fullscreen widget editor

**Add widget in fullscreen** on the Desktop sidebar opens the gallery.
Pick a category or search by name or description. The previews use example
values and make no live subscriptions. **Import dashboard** opens the Lovelace
editor. Choose **Home Assistant entity** to
browse a paired home. Select **Edit selected widget** to see an existing
widget alongside its settings. **Done** returns to the board. The first
**+** opens the compact picker and the side inspector. The second opens
fullscreen. Both work on freeform grids and imported dashboards. Press
**Ctrl+I** to reopen the side inspector.

### Drop a document on the grid

Drag a file from Explorer onto a freeform board or an imported Home Assistant
dashboard. On a dashboard, WHAT saves the viewer separately from the Lovelace
YAML in the same profile. WHAT places viewers near the drop point and moves
them inward at the edges of the screen. If you drop several files together,
WHAT arranges them in rows and adjusts the view when needed. Press **Ctrl+0**
to find viewers that are off screen. Drag or resize a viewer in Edit mode.
It remembers its page, zoom and text mode in the profile. Removing it leaves
the file untouched. Use **Replace document** if the file moves.

| File | Preview |
| --- | --- |
| PNG, JPEG, BMP and WebP | Image preview with zoom. Large photos are scaled down to fit 2048 × 2048. |
| GIF | Animated playback while the viewer is active. Files up to 16 MiB are supported, subject to a decoded frame memory limit. |
| PDF | One page at a time using Windows PDF rendering |
| DOCX and PPTX | Simplified formatted text and embedded images, slide navigation and a text view |
| XLSX | A text preview of each worksheet. Blank cells keep their column positions and gaps of up to 32 blank rows keep their spacing. Larger gaps show a count. |
| DOC, PPT and XLS | Extracted text when the Windows indexing filter for the format is installed |
| TXT, Markdown, logs, YAML, JSON, XML, CSV, source and config files | Plain text, up to 262,144 characters |

The plain-text preview shows a notice when it reaches its limit. UTF-8 and
UTF-16 or UTF-32 files with a byte order mark are supported. An emoji that
needs two UTF-16 units stays intact or is omitted at the cutoff. Worksheet
columns are measured in the background. Preview notices span the sheet
without widening every column. Pronunciation hints stay out of cell values.

Use a local drive or a mapped drive letter. A mapped drive needs to be
connected when WHAT reads the file. Office and PDF previews accept files up to
128 MiB. Complex layouts, fonts, charts, animations and password-protected
documents may be unavailable. The viewer does not run macros or scripts.

WHAT reads previews in a separate process. If a mapped drive or document
filter stops responding, the viewer times out after 20 seconds. Closing the
viewer or choosing another document cancels the old read. If the drive is
unavailable, reconnect it under the same letter and click **Reload**. The
viewer keeps the link, page and zoom. Use **Replace document** if the file
has moved.

The original file stays in place. Windows protects the reference for your
account. Both **Export Profile** and a full Settings export replace the
linked title with **Document** and remove the file reference. Importing an
older export also clears these links in the imported copy. Use **Replace
document** to link the file again.

## Monitor controls

Enable [DDC/CI under Windows → Displays](DISPLAYS.md) in Modules. On a board,
choose **Add to board → Desktop → Monitor controls**, then choose the screen
in the card or its properties. Add one card for each display you want to
control. The card remembers the Windows monitor ID in `settings.monitorId`.
An absent monitor leaves the card waiting until it returns or you choose a
different monitor. Moving a cable to another port may change the ID.

Brightness and contrast are applied on release. Choosing another input asks
for confirmation because the screen may stop showing the PC. The widget
works locally even when Home Assistant is offline.

## Lovelace dashboards and cards

While panning or zooming, WHAT groups changes to the visible list of entities
for up to 135 ms per home. Updates to existing entities keep arriving. Changing
the visible list in one home does not delay a subscription in another home.

### Import from a paired home

1. In Home Assistant, open **Settings → Devices & services → WHAT → Configure → Shared entities** for this PC. With the updated WHAT integration, enable **View all entities** and **Allow dashboard imports**. Only enable these on a trusted PC. The PC can read the entire dashboard, including private text, links, hidden tabs and custom card options, before you select tabs. The permission grants no new controls.
2. In WHAT Desktop, choose **Profiles → Import from Home Assistant**. Alternatively, open the dashboard icon on a freeform grid and choose **From Home Assistant**. Select your home and dashboard.
3. Leave all tabs checked or select the tabs you want. Include a visible main tab and any subviews its links need. On a freeform grid, **Pick one card** lets you add just one widget. Select the whole group for protected buttons and conditional cards. For a section with visibility rules, import the tab so its rules stay attached.
4. Choose **Preview import**. Check the layout, controls, any compatibility warnings and the profile name. Choose **Create profile** or **Add card**. Cancel to leave your local board untouched.

**Change selection** returns to your previous choice. For one card, WHAT can
follow its tab if Home Assistant reorders the tabs. If the tab is ambiguous
or the card changes, moves or becomes restricted, choose the card again.
WHAT forgets this temporary selection when you close the editor.

WHAT requests saved dashboard data through the paired connection and generates editable YAML locally. Comments and file formatting are lost. The preview does not run third-party JavaScript. Unsupported options may display differently. Admin-only dashboards, generated dashboards, protected values and YAML that depends on external files are excluded. The incoming configuration is limited to 2 MiB and must fit the Desktop layout limits.

**Include new tabs on refresh** starts checked for a new full dashboard. Clear it to keep just the current tabs. Selecting individual tabs also clears it. To follow future additions again, select all current tabs and check the option. Your fixed selection stays fixed even if the other tabs temporarily disappear from Home Assistant.

**Refresh a copy** by opening the dashboard icon on that profile, then **Refresh from HA**. WHAT matches tabs by path or a unique original title when there is no path. Reselect unnamed or ambiguous tabs and any pathless tabs saved by an older version. A stable path in Home Assistant makes refresh more reliable. Editing the local **Dashboard path** changes how links open inside WHAT and keeps the original import source for the same home.

Select **Review changes** and inspect the preview. **Back up and replace** saves the previous profile under a unique backup name and replaces the local dashboard, including any local YAML edits. Native grid widgets stay in place. Switch to the backup in **Profiles** to recover the old version. There is no background sync or write back to Home Assistant.

The review shows the number of new or changed tabs after your draft passes validation. The source home stays fixed when you browse entities for an imported card. Close the review to cancel a pending conversion.

If WHAT reports that a profile changed outside the app, your external file is still on disk. With no pending local edits, switch to another profile and back to reload it. To keep pending local edits too, move the changed file to a safe location and retry saving. Keep the two versions separate until you have checked both.

### Paste YAML manually

1. In Home Assistant, edit the dashboard and copy the YAML from its **Raw configuration editor**. To copy one card, open its editor and choose **Show code editor**.
2. In WHAT Desktop, open **Profiles → Import Lovelace YAML**. You can also use the dashboard icon below **+** on the right sidebar.
3. Paste the YAML and pick a paired home. If you haven't paired a home yet, you can save, edit and export a draft. The preview sends no commands and subscribes to no entities.
4. For a dashboard, check the new profile name and choose **Create profile**. Your previous profile stays in **Profiles**. For one card, choose **Add card** on a freeform grid.

Large YAML imports are checked in the background. If you edit the text
again, the editor ignores results for earlier versions. Wait for the current
preview to finish before saving.

**Visual editor** shows common fields first. Under **Card options** or
**Dashboard options**, choose a configured key to edit its value. Open a
group or list to edit a nested field. For example, open `entities`, select
the second series and add `y_axis` as text with the value `secondary`.
Use **Up** and **Down** to reorder a list. **+ Option** suggests fields
for the selected card and accepts custom keys with a value type of your
choice. Switching back to YAML keeps the other options and reformats the
document. Cancelling leaves the board unchanged.

The editor can store fields that have no native renderer. Browser JavaScript,
frontend plug-ins, CSS and custom formatter code stay in the YAML. Use
**Home Assistant Web** for those effects. The editor never installs a HACS
resource or runs a script from an imported card.

Some custom button cards inherit behaviour from a template or depend on a
lock or protection rule. WHAT leaves those buttons read-only when it cannot
apply the rule. Supported buttons ask for confirmation when the card or
gesture requests it. Use Home Assistant Web for the original HACS controls.

Try this dashboard with your own entity IDs.

```yaml
title: Downstairs
views:
  - title: Kitchen
    type: sections
    sections:
      - type: grid
        cards:
          - type: heading
            heading: Kitchen
          - type: tile
            entity: light.kitchen
            features:
              - type: light-brightness
          - type: gauge
            entity: sensor.kitchen_humidity
            min: 0
            max: 100
```

**Move around a dashboard.** WHAT places the visible Home Assistant views side by side on the Desktop grid in their original order. A wide gap separates each page. On a two-page dashboard, each page links directly to the other by name. On larger dashboards use the arrows to move to a neighbour, or choose **Jump to page** to go straight to any listed page. The links travel with the page and work on existing imports. They leave the saved YAML untouched.

Use Shift+wheel to move sideways, or pan with a touchpad, middle-drag or Shift-drag. Ctrl+wheel zooms around the pointer. **Ctrl+0** returns to the top of the current page at your default zoom, then pans or zooms out if needed to show widgets you added to the dashboard. Lists inside cards and the YAML editor still scroll independently.

When you stop moving, WHAT prepares adjacent pages and a limited number of small tabs in the background. Inactive tabs don't subscribe to entities or start camera streams. Large or dynamic tabs load when you select them. The Performance widget's **Pin HUD** option lets you check page motion and first-frame time while moving around the dashboard.

Adding or editing a different card keeps your page, pan, zoom and selected nested tabs. This includes tabs inside conditional and auto-entities cards. Replacing a card clears its own saved choices. Replacing the whole dashboard starts at the first available page.

**Edit or share a dashboard.** Use **+ → Add Lovelace card to this view** to add a card to the current view. Choose **Edit** and the pencil on a card to change its common fields or edit its YAML. Use the dashboard icon for the whole dashboard. Choose **Copy YAML** to copy the local version back to Home Assistant. WHAT does not update the original dashboard automatically.

To activate an offline draft, open the whole dashboard, choose a home, review the YAML and save. Editing an individual card leaves the dashboard's approval unchanged. When you add a section to a view that previously held cards directly, WHAT keeps those cards in the first section.

**Link views.** For links such as `/dashboard-home/kitchen`, enter `/dashboard-home` in **Dashboard path**. WHAT saves this setting with the profile. If left blank, it uses the dashboard's `url_path` or `/lovelace`. Subviews and views marked `visible: false` open through local links and stay out of the grid and page list. Links to other dashboards stay blocked. **Back** follows the views you visited unless a subview supplies its own `back_path`.

**Combine cards from several homes.** A dashboard uses one paired installation. On a freeform grid, each Lovelace card can use a different home. Select the card in Edit mode and choose **Edit or copy Lovelace card** in the inspector. The separate **Selected widget → YAML** tab also includes WHAT's grid coordinates and settings.

**Add from Sensor Browser.** On a dashboard, **Add to WHAT Desktop** creates a tile in the current view, in the last section if the view has sections. Select an entity from the dashboard's home. A panel view can contain only one card.

### Compatibility

WHAT renders supported cards with its native controls. Layouts adapt to the available width, so spacing and controls can differ from the web dashboard.

For a template card with a toggle action, set the card's `entity` explicitly. WHAT can read an entity from a caption expression for display. It cannot use that lookup alone to decide which device to switch. If a permission changes during a press or confirmation, release the pointer and choose the action again.

| Feature | Desktop behaviour |
| --- | --- |
| Views | Sections, masonry, sidebar, panel, linked pages and subviews. Views restricted to named HA users stay hidden. |
| Layout | Grids, horizontal and vertical stacks, headings with entity or button badges, conditional cards and common entity filters. State and numeric conditions support entity lists and comparisons against another entity in the same home. Unsupported visibility rules stay hidden outside Edit mode. |
| Controls | Tiles, buttons, lights, climate, media and other entity controls use the actions granted to this PC. Tap, hold and double-tap can open details, navigate, toggle or call a supported action for one entity. |
| Readings | Entities, glance, sensors, gauges, weather, camera video and snapshots, calendar and to-do cards. History and statistics graphs share a time axis and can use independent vertical scales. |
| Web content | Markdown displays as plain text. Unsupported cards keep their YAML and show a placeholder. WHAT does not run dashboard JavaScript, load external images or open arbitrary links. Use Home Assistant Web for the original frontend. |

### Community dashboard cards

Choose **Profiles → Import Lovelace YAML** and paste the complete dashboard
so WHAT can find its views and reusable card definitions. Review the dashboard before connecting a home.
WHAT draws supported parts locally. The dashboard keeps its YAML even when
a particular card or option has no native equivalent.

| Card family | Native interpretation |
| --- | --- |
| [layout-card](https://github.com/thomasloven/lovelace-layout-card) | Horizontal, vertical, grid and masonry layouts including `custom:horizontal-layout` as the view type. Column count adapts to the window. |
| Stacks, [tabbed-card](https://github.com/kinghat/tabbed-card), swipe and expander cards | Stacks, tabs, pages and collapsible groups |
| [Mushroom](https://github.com/piitaya/lovelace-mushroom), Bubble, mini-media-player, light and thermostat cards | Supported entity controls, chips, headings and permitted template captions. Bubble pop-ups require the web frontend. |
| [button-card](https://github.com/custom-cards/button-card) | Common state rules, supported actions, labels, colours, icons and selected literal sensor references in custom fields. Dynamic JavaScript is never evaluated. |
| [Mini Graph](https://github.com/kalkih/mini-graph-card), [ApexCharts](https://github.com/RomRider/apexcharts-card), [Plotly](https://github.com/dbuezas/lovelace-plotly-graph-card), Uptime and WHAT Sensor Graph | A combined native graph interprets supported series, axes and display settings. Browser-only transforms and nonnumeric timelines need the original frontend. The WHAT Display Layout card shows the linked entity and, with integration 0.0.6, a read-only diagram of enabled monitors. |
| [state-switch](https://github.com/thomasloven/lovelace-state-switch) | Current shared entity state and a default card. Browser identity and user rules require the original frontend. |
| [Decluttering](https://github.com/custom-cards/decluttering-card) and [Streamline](https://github.com/brunosabot/streamline-card) | One level of inline card templates with scalar variables and defaults |
| Auto-entities, device-card and Volcano Hybrid | Fixed children, literal entity IDs, simple domain lists or shared device entities. Device lookup requires WHAT integration 0.0.6. |
| [Blind Card](https://github.com/tungmeister/hass-blind-card) | Reported opening with left or right controls, top or bottom captions and a literal blind colour. Motor actions need individual grants. |

**Hide empty stacks.** For [auto-entities](https://github.com/thomasloven/lovelace-auto-entities#usage) with fixed cards and `show_empty: false`, Desktop checks literal `entity_id` entries in the include and exclude lists. The stack appears when a matching shared entity has a state. An offline device reporting `unavailable` still counts. Integration 0.0.12 distinguishes that from a registry entry with no state. Use Home Assistant Web for wildcard rules, templates or a fallback card. A visibility rule can depend on up to 128 different entities.

On literal auto-entities lists, `unique: true` keeps the first copy of each
supported row, including its label and precision. Use `unique: entity` to
keep one row for each ID even if the labels differ. Only the options
rendered by Desktop participate in this comparison. [Auto-entities source](https://github.com/thomasloven/lovelace-auto-entities/blob/master/src/main.ts)

[Mushroom chips](https://github.com/piitaya/lovelace-mushroom/blob/main/docs/cards/chips.md)
can align to the start, centre or end of a row, or use `alignment: justify`
to spread the chips across the row. Hidden chips leave no gap. A new
reading keeps its chip width so the neighbouring targets stay put.
Number cards accept literal icon colours. An
[expander](https://github.com/Alia5/lovelace-expander-card) with `clear: true`
keeps its open header transparent unless a button background was specified.

For each `cover` in a blind card, the editor suggests `blind_color`,
`title_position` and `buttons_position`. A missing position never becomes
a guessed percentage for an open blind. When a card requests inverted
percentages or commands, Desktop keeps the ordinary labelled controls
and the reported Home Assistant direction. Check the labels before use.

A button can call a named [Home Assistant script](https://www.home-assistant.io/integrations/script/)
or use `script.turn_on` with a single script target and no variables. Both
require the grant to run that script. Integration 0.0.6 supports an explicit
toggle on a shared script with no fields when Home Assistant offers the
toggle service. An unconfigured button never toggles a script by default.

Button cards can use literal padding on the card and state label. Supply one to
four pixel lengths in CSS order or zero. A single percentage on the card uses
the card width. WHAT limits padding to 32 px on the card and 16 px on the state.
Narrow cards reserve space for a caption. State backgrounds, rounded icon
cells and small single-axis icon offsets such as `translateY(-1px)` are drawn
locally. Moving the glyph keeps the icon action inside its cell. Unrecognised
expressions use the native defaults.

Button captions accept a pixel font size on the card or an individual name,
label or state. Use `uppercase`, `lowercase`, `capitalize` or `none` for
`text-transform`. The name also accepts top and bottom padding up to 16 px.
Height and minimum height use a 36–180 px range. A button aspect ratio such
as `1/1` requests a square face. WHAT caps the requested height at 540 px
and allows more room for controls or text if needed.

Some square button cards hide the usual name, state and icon and use a
custom field to draw a percentage ring. WHAT recognises a circle referring
to the main sensor and draws its own ring. The main reading keeps its unit.
Only a percentage fills the ring. Extra readings come from fixed sensor
references and require review on imported profiles. Colours and layout can
differ from the original. WHAT never runs the script or loads its SVG.

For exact CSS, browser scripting, third-party chart engines or other frontend behaviour,
open **Home Assistant Web**. Native rendering does not install HACS resources
or modify the original dashboard. Custom fields, generated rows and expanded
card definitions count towards the local rendering limits.

**Large entity filters.** Use the arrows to check the next or previous group of entities. The range counts the rows being checked, including rows that don't match. Only the current page is evaluated. Each home can stream up to 128 distinct subscriptions at once. A filter can shrink its page to make room for a visible control. If results are partial, choose **Smaller pages** or free up subscriptions. A paused filter can be restarted with **Retry**.

Paste one expanded YAML document, up to 2 MiB and 512 cards, badges and entity rows combined. Expand includes, anchors and aliases first. Keep secrets out of the YAML. WHAT retains the pasted source until a visual or individual card edit rewrites it. That rewrite keeps other options but can change formatting and remove comments.

Lovelace YAML is included in profile and full configuration exports, including any URLs and action parameters you pasted. Check it before sharing. When you import a shared `.whatdesktop` profile, select a home and review the YAML before enabling controls.

## Editing widget YAML

Select a widget in **Edit** mode and open **Selected widget → YAML**. Choose
**Apply YAML** to update the canvas or **Visual editor** to apply and return
to the form. Invalid edits stay in the editor with an error. **Discard edits**
reloads the current widget. Unapplied drafts last for the current session.

Each grid lives in `profiles/<profile name>.yaml`. Its `widgets` list contains
the same mappings shown in the inspector. For example, this entry puts a
performance widget 120 board pixels from the origin on the X axis.

```yaml
layout_version: 1
profile: {name: Work, version: 1}
settings: {}
widgets:
  - id: desk-performance
    name: Desk performance
    type: desktop
    subtype: Performance
    location: {x: 120, y: 40}
    size: {width: 320, height: 240}
    state: {collapsed: false, expanded_height: 240}
    settings:
      icon: mdi:chart-line
      iconColor: ""
      measuring: true
```

The inspector edits one mapping, starting at `id`. Keep the ID when renaming
or moving a widget so shortcuts still find it. The type groups widgets into
`desktop`, `navigation` and `home_assistant`. The subtype selects the specific
widget, such as `HaLight` or `HaClimate`. Its options and installation-specific
entity bindings live under `settings`. Navigation shortcuts size themselves
from their labels. Each subtype lists its editable defaults. An empty icon uses
the widget’s icon, and an empty icon colour follows the app accent. For gauges,
leave either limit at `null` to use the entity’s range. Pausing the Performance
widget sets `measuring: false` and persists across restarts.

`state.collapsed` controls whether a card opens folded. Its `expanded_height`
is the height it returns to when expanded. Resizing a card updates both heights.
For a bound Home Assistant widget, **Show live entity data** shows the current
state, attributes and controls shared with this PC by the selected installation.
These values are read-only and stay out of profile exports.

Use the inspector while WHAT is running, or close WHAT
before editing profile files directly. Saving regenerates the YAML formatting
and removes comments.

Existing layouts convert on their next save. WHAT also reads older shared
profile exports. New `.whatdesktop` exports contain YAML and require a WHAT
version with support for the widget `state` field.

## Live Jinja templates

In **Edit → Selected widget → Visual editor → Widget templates**, choose a field,
enter an expression, and check the live preview. **Apply field** saves the expression.
The YAML editor accepts the same expressions as quoted strings. For example, these
fields give a widget a live temperature caption and an icon that follows a light.

```yaml
name: "Desk · {{ states('light.desk') | title }}"
settings:
  caption: "Room temperature · {{ states('sensor.room_temperature') }} °C"
  icon: "{{ 'mdi:lightbulb-on' if is_state('light.desk', 'on') else 'mdi:lightbulb-outline' }}"
  iconColor: "{{ '#ffd26e' if is_state('light.desk', 'on') else '#8796a8' }}"
  visible: "{{ has_value('sensor.room_temperature') }}"
```

Merge these fields into the widget's existing YAML. Edit mode keeps conditionally
hidden widgets selectable. Sensor values, chart ranges and hover labels default
to at most two decimal places, with no extra zeros. The raw values still drive
plots and controls. Set **Decimal places** (0–6) to override the default. Imported
cards can specify `precision` or `decimals`, including per-series overrides. Gauges
also accept numeric minimum, maximum and warning threshold templates. Home markers
can template their label. Widget IDs, positions, sizes, entity bindings and service
names are fixed values.

**Template home** defaults to the widget's displayed entity home, then its action
home, then the Desktop default. Choose a specific installation to override it.
For a saved action argument, select **Template** beside the argument or put the
expression in `settings.action.data`. The action's home evaluates the argument
when you click and validates the result before running the service. Each action
can use up to 16 templated arguments. Literal values do not count towards this
limit. Previewing only reads shared state.

Use literal entity IDs with `states()`, `state_attr()`, `is_state()`,
`is_state_attr()` and `has_value()`. Integration 0.0.6 also accepts
`what_is_number('sensor.example')` for a numeric state check on a shared entity. The renderer supports conditions, numeric
arithmetic and filters including `float`, `int`, `round`, `default` and `title`.
For loops, dynamic entity discovery or time-driven calculations, define a template
sensor in Home Assistant and share its result. Each expression can reference up to
16 entities and contain up to 1,024 characters. Both the Windows app and the
integration need widget template support. The paired API and MQTT carry live updates.

## Home Assistant widgets

You can also open **Sensors > Home Assistant**, choose a home and select an
entity to try its controls. **Add to WHAT Desktop** adds that entity to the
current Desktop profile with its installation already selected. New cards take
their starting height from the entity. The title follows Home Assistant renames
until you enter a custom title. Set `settings.followEntityName` to `true` in
the widget YAML to follow the entity name again.

If you choose a WHAT sensor from this PC, Desktop reads its current value directly
from Windows once the selected home confirms the sensor's identity. For example,
a renamed HWiNFO CPU temperature still uses the local reading and its unit. The
widget shows **WHAT Windows · This PC** and can keep updating while that home is
offline. If the local reading stops, Desktop uses the home's value when available.
Sensors from another PC, Home Assistant attributes and recorded history continue
to use the selected home. Actions always use that home's permissions.

Each home can supply live updates for up to 128 distinct entities at once.
At that limit, the Sensor Browser labels additional readings **Snapshot** and
resumes live updates when a slot opens. If a widget displays one entity and
operates another, **Controls** identifies the action entity and its home.
Each Desktop profile holds up to 512 widgets.

1. Pair the PC with each Home Assistant installation you want to use. **Control shared entities** is the default. It lets the PC use supported controls for that home’s current and future entities, including locks and scripts. Choose **View only** for a monitoring screen or choose individual controls for a restricted PC.
2. In WHAT Desktop, choose **Edit > + > Home Assistant entity**. Select a home, then search by name, entity ID, device or area. Choose an entity once and select **Done**. Its tile follows that entity’s live state, capabilities and permissions.
3. For example, selecting `climate.air_con` gives you its available HVAC modes, temperature limits, fan speeds and presets. A thermostat with separate heating and cooling targets gets two setpoints. Selecting a light gives you brightness, colour, colour temperature and effects when supported. Any shared entity can be selected, including a custom integration’s sensor.
4. To design your own control, choose a widget such as Button or Slider. You can bind its display and action separately. For example, a button can run a heating script and show a room temperature.

To change which entities a PC can see or operate, open **Settings > Devices & services > WHAT > Configure > Shared entities** for that PC in the relevant home. Existing pairings with saved restrictions keep them when you update. Pairings that have never had Desktop sharing configured use the default.

The entity picker loads 25 results at a time as you scroll. It reuses the
visible rows and keeps your position while the next results arrive. With
integration 0.0.6 or later, the server can reuse the sorted list for up to 30 seconds.
If Home Assistant is busy, the picker retries the same batch up to three times.
Changing the search or leaving the picker cancels the retries.
Start a fresh search to see newly added entities right away. Embedded
entity-filter cards have their own limit for live subscriptions.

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
calendar events, to-do lists, images and cameras. Legacy group widgets list members that the selected home lets that PC view. A history graph needs Home Assistant's recorder
to have history for that entity. Hover over the graph to see the nearest recorded
reading, its unit when available, and its timestamp in your PC's time zone. This also works
in the Sensor Browser's live widget preview. Device controls depend on the features the entity exposes.

### Compare sensor histories

Use **History graph** and choose the first sensor. In the inspector, choose
**Add series** to add readings from the same Home Assistant installation.
Choose **Auto** to group by unit, or **Left** and **Right** to place each
series explicitly. The inspector has separate bounds for each side. Leave
either bound blank to fit the data. A value such as `~100` is a soft bound
that expands to fit readings outside it. A fixed limit stays in place even
when all readings are identical. With two fixed limits they take precedence
over a minimum range. Auto uses the chosen axis for both value multipliers
and state labels, including the current value above the graph.

Use **Advanced options** to edit additional keys, then **Apply options**.
The same settings are available in the widget YAML. This example shows a
temperature with a fixed 0–100% load scale on the right. Replace the
installation and entity IDs with your own. Keep the other widget fields.

```yaml
settings:
  display:
    installationId: home
    entityId: sensor.cpu_temperature
  graph:
    hours_to_show: 1
    points_per_hour: 30
    aggregate_func: max
    smoothing: false
    line_width: 4
    lower_bound_secondary: 0
    upper_bound_secondary: 100
    primary:
      name: CPU
      color: '#dd5c41'
      show_fill: true
      y_axis: primary
    entities:
      - entity: sensor.cpu_load
        name: Load
        color: '#4096d7'
        decimals: 1
        y_axis: secondary
        show_fill: false
    show:
      legend: true
      labels: true
      labels_secondary: true
```

An imported Lovelace graph keeps its original syntax. Its first series stays
in `entities`, `series` or `slots`. Supported settings include line or bar
style, smoothing, colour thresholds, markers, fill, precision, state labels,
legend, average and extrema. Set `show_indicator: true` on a mini-graph series
to put a small colour swatch beside its current value. Adaptive text colour
is controlled separately. The graph handles up to 16 series. Hover to
inspect a timestamp. Graphs break across missing readings. Hidden lines do
not fetch history. Each reading requires its own view grant.

When you switch tabs, the live value can appear before the graph. Two
background workers can draw charts while you navigate. Each chart combines
changes that arrive while a drawing is in progress. WHAT
can start up to four history reads together per Home Assistant connection.
Larger dashboards load in groups so camera previews and controls can still
respond. If a sensor stops being shared, WHAT clears the plot and redraws
the remaining series. A drawing started before the permission change
cannot put the old line back on screen.

Use integration **0.0.14** for custom windows, numeric attributes and recorder
statistics. Raw history covers up to 24 hours. Longer ranges use available
statistics up to 366 days. Five-minute statistics cover up to 31 days.
Choose `period` and `stat_types` for recorded statistics such as mean,
minimum or maximum. The raw-history `aggregate_func` setting does not
recalculate those statistics. The integration returns at most 720 points per series.
Only sensor states have statistics. For a numeric attribute, use a window
of up to 24 hours with the period set to Auto. A verified local PC reading
can still show its current value offline. Recorder history needs an active
Home Assistant connection and permission for that entity.
`update_interval` paces live graph samples. The separate `history_interval`
defaults to 60 seconds, or five minutes for statistics. The minimum history
refresh is 15 seconds. Neither option changes the underlying sensor rate.

For text states, set `state_map: [away, home]` on a series to plot
`away` as 0 and `home` as 1. The order applies to both live values and raw
history. Choose a window of 24 hours or less and leave the period on Auto.
Missing, unavailable and unrecognised text readings leave a gap.

### Live camera video

Use Windows **0.0.2-beta.18** or later and Home Assistant integration **0.0.10**
or later. After updating the integration, restart Home Assistant. Select the
local WHAT API connection and share the camera with the PC. View access is enough.

Select the camera widget and choose **Live video · 24 FPS** in its properties.
Choose 5, 10, 15, 24 or 30 FPS to suit the source and network. **Snapshots · 1 FPS**
uses still images. Camera and Home Assistant entity widgets save this choice in
`cameraFps`. A saved choice takes precedence over the new 24 FPS default.
Imported picture cards with `camera_view: live` target 24 FPS. Automatic
picture cards and those with no `camera_view` use snapshots at up to 1 FPS.
Advanced Camera Card and Frigate imports retain their live default and
respect an explicit non-live `view.default`. For live views, `live.auto_play: []`
shows **Play**. The stopped tile requests neither video nor snapshots.
**Stop**, hiding the tile or losing camera access clears the playback choice.
The `visible` trigger starts a visible tile. With `selected` alone, a
single camera starts automatically. Stacks of several cameras have no
selected slide, so each tile waits for **Play**.

For the [Advanced Camera Card status bar](https://github.com/dermotduffy/advanced-camera-card/blob/main/docs/configuration/status-bar.md),
`status_bar.style: none` hides the badge on healthy live video. The
`hover` and `hover-card` settings show it when the pointer is over the
preview. Use `overlay` to keep it visible. An explicit
`status_bar.position: bottom` places it at the lower edge of the preview.
The default position in WHAT is the top. Snapshots remain
labelled, and a stalled or unchanged picture still shows a warning and
**Retry**. The status bar setting does not change camera access.

For [picture cards](https://www.home-assistant.io/dashboards/picture-entity/),
`aspect_ratio` sizes the preview. Examples include `16:9`, `16x9`, `1.78`
and `75%`. Set `fit_mode` to `contain` to keep the whole picture, `cover`
to crop it to the preview or `fill` to stretch it. The native default keeps
the whole picture. A [static Advanced Camera Card](https://github.com/dermotduffy/advanced-camera-card/blob/main/docs/configuration/dimensions.md)
uses `dimensions.aspect_ratio_mode: static` and `dimensions.aspect_ratio`
for each tile including its heading. A missing static ratio defaults to 16:9.
The preview stays between 80 and 1,080 logical pixels tall. Other camera modes
keep the regular preview height while frames load.

**Live** means the widget is receiving video over the paired connection.
The badge counts frames received each second, including repeated pictures.
The target rate is an upper limit. The camera, Home Assistant host and network
determine how many frames arrive. When the same picture keeps arriving,
WHAT shows **Picture unchanged**. A still scene can cause this. **Waiting**
means no frames arrived for at least three seconds. You can retry manually.

Video is silent, up to 960 × 540, with two live streams per local connection.
Two visible copies of the same camera can share a live stream when they use
the same Home Assistant connection, camera binding and frame rate, and WHAT
can verify the camera against the current entity registry. Hiding or removing
one copy leaves the other playing. The last copy releases the stream. A new
connection starts fresh without replaying pictures from the previous one.

**Snapshot** means the widget is showing still images. Hover over the badge
to check the selected preview rate, availability of a local live connection
or the reason for a retry. Older companions, MQTT and cloud routes stay on snapshots.
A tile waiting for one of the two live slots requests at most two snapshots
per second. Live playback can start as soon as a slot opens. Camera previews
and other detail reads, such as history and calendar, take turns when both
are queued. If the connection is busy, retries start after
1.5 seconds and back off to 30 seconds. If an established live feed drops,
the tile tries to reconnect after 1.5 seconds. During that short wait or a
busy response, it asks for at most two snapshots per second. If no stream starts or the
camera returns only one picture, it uses snapshots and retries live playback
after 30 seconds. Stale snapshots show the last change time.

Use Windows **0.0.2-beta.20** and companion **0.0.11** or later for camera
handoff between views, MJPEG thumbnail handling and the camera’s configured
RTSP transport. Restart Home Assistant after updating the companion.

Windows **0.0.2-beta.21** and companion **0.0.12** also keep video playing
when you enable a standby route without switching connections. Changes to
PC sensor publishing no longer drop the initial camera capability message.
For Generic Camera, WHAT follows the camera's Basic or Digest authentication
and certificate verification settings. Isolated damaged MJPEG frames and
invalid RTSP packets are skipped. If the source stops delivering valid
pictures, the tile falls back to snapshots.

For Creality K2 cameras, use a camera entity that provides a go2rtc RTSP feed
or a working MJPEG camera. A direct WebRTC-only camera without either stream
cannot play in the tile. Use Home Assistant Web for that camera. Camera URLs
and credentials stay in Home Assistant.

On a Lovelace `picture-entity` card, `camera_image` can show a different
entity from the one named in `entity`. For example, a door sensor can show
the front camera while keeping the door's status and tap actions. The home
must allow access to each entity. Opening **More Info** for the camera
already on the card keeps the same preview running.

Snapshot mode slows down for repeated pictures. When a Creality camera returns
an old picture, the companion can try a fresh frame from its Home Assistant
stream. Still-image entities refresh once a minute.

For a device or area action, an integration-specific action or an administrative operation,
save the exact action in the integration's options and enable it for that PC. To use a
blueprint, create its script or automation in Home Assistant first. For configuration screens,
the Home Assistant page widget opens the selected installation in the browser, where you
sign in as usual. [Home Assistant permission and action setup](https://github.com/Chuffnugget/what-integration/blob/main/documentation/DESKTOP.md)

When importing a shared desktop profile, choose which local installation corresponds
to each home, or leave it unassigned. Select each action again in the widget editor
before using it. For an automatic entity widget or a Light widget, selecting the entity again confirms the control target.
Shared profiles omit saved WHAT action arguments and installation-specific
registry IDs. Embedded Lovelace YAML remains intact. A full WHAT configuration backup keeps the original bindings.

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
**Desktop** in WHAT's sidebar to open or restore the canvas. To bring it over
other apps, use the [Desktop hotkey](#desktop-hotkey).
Both views share WHAT's taskbar presence. You can add a
dedicated Desktop shortcut on WHAT's **Taskbar** page. The tray menu also
provides windowed, minimise and close actions.

The module settings display the absolute profile folder. It is `desktop/` inside
the current WHAT data folder, containing `global.yaml`, `profiles/` and
legacy `widgets.ini` if present. WHAT reads older collapse settings from that file
and stores them in the grid YAML on save. WHAT's full configuration export includes **all Desktop profiles**,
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
