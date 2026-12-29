<p align="center">
  <img src="assets/what-logo.gif" width="140" alt="Animated WHAT logo">
</p>
<h1 align="center">WHAT</h1>
<p align="center"><strong>Windows Home Assistant Toolkit</strong></p>

<p align="center">
  <a href="https://github.com/Chuffnugget/what-windows/releases">
    <img src="https://img.shields.io/github/downloads/Chuffnugget/what-windows/total?label=release%20downloads" alt="Release downloads">
  </a>
  <a href="https://github.com/Chuffnugget/what-windows/actions/workflows/windows-release.yml">
    <img src="https://github.com/Chuffnugget/what-windows/actions/workflows/windows-release.yml/badge.svg?branch=main" alt="Windows build and release">
  </a>
  <a href="https://github.com/Chuffnugget/what-windows/releases">
    <img src="https://img.shields.io/github/v/release/Chuffnugget/what-windows?include_prereleases" alt="Latest release, including betas">
  </a>
  <a href="LICENSE">
    <img src="https://img.shields.io/badge/License-LGPL--3.0--or--later-blue.svg" alt="Licence: LGPL-3.0-or-later">
  </a>
</p>
<p align="center">
  <a href="https://www.paypal.me/chuffnugget">
    <img src="https://img.shields.io/badge/PayPal.Me-chuffnugget-00457C?logo=paypal" alt="PayPal.Me">
  </a>
  <a href="https://coff.ee/chuffnugget">
    <img src="https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png" alt="Buy Me A Coffee" height="20">
  </a>
</p>

WHAT (Windows Home Assistant Toolkit) connects Windows PCs to Home Assistant for
monitoring and control. It supports Windows APIs for audio, media, displays,
notifications and Dynamic Lighting; HWiNFO and Core Temp shared memory; NVIDIA
NVML, BEACN, VB-Audio Voicemeeter, the f.lux LAN API, Corsair iCUE RGB and
Automation, and Wallpaper Engine. Custom sensors,
saved commands and an embedded Home Assistant dashboard are included. Connect
one or more Home Assistant installations through WHAT API or MQTT, and choose
which readings and controls each can access.

[Home Assistant integration](https://github.com/Chuffnugget/what-integration#readme) - install alongside this Windows app.

![WHAT Overview showing Home Assistant connectivity, shared sensors and module status](documentation/images/what-overview.png)

This repository contains the Windows application. It targets Windows 11 x64 and
native ARM64. ARM64 support is awaiting hardware validation and has a smaller
supported module set. See [building for ARM64](documentation/RELEASE.md#native-windows-arm64).
The companion integration requires Home Assistant 2026.9+.

## Get started

Download the latest stable Windows installer for your PC:

| PC type | Installer |
| --- | --- |
| Intel / AMD (x64) | [Download x64 Setup EXE](https://github.com/Chuffnugget/what-windows/releases/latest/download/WHAT-Windows-x64-Setup.exe) |
| Windows on ARM (ARM64) | [Download ARM64 Setup EXE](https://github.com/Chuffnugget/what-windows/releases/latest/download/WHAT-Windows-arm64-Setup.exe) |

These links follow stable releases only. Until the first stable release is published,
use the [beta installers on Windows releases](https://github.com/Chuffnugget/what-windows/releases).

1. Run the installer and open WHAT. The installed edition supports notification
   collection and automatic update installation. For portable use, download the
   matching portable ZIP from [Windows releases](https://github.com/Chuffnugget/what-windows/releases),
   extract it completely and run `WHAT.exe`.
2. In Home Assistant, open **HACS**, search for **WHAT** and download the
   integration. Restart Home Assistant. If you can't find WHAT or don't use
   HACS, see the [alternative installation steps](https://github.com/Chuffnugget/what-integration#install-and-pair).
3. Open **Wizard** to choose the connection, configure pairing and try the
   animated Desktop preview. Click any step to switch sections without losing a
   draft. **Pairing** remembers your selection between steps, even while you
   have edits open for a different home. **Review** reads saved settings
   when you enter the step and distinguishes homes with the same name.
   During a connection change it shows the active protocol and the one
   being checked separately. It updates when the check succeeds or WHAT
   keeps the previous connection.
   Under **This PC**, open the relevant settings or choose which readings to
   share. Use **Back to Wizard review** to see your saved changes.
   The optional **Test connection** buttons in the Wizard and Settings use the
   values in the form. You can finish setup while Home Assistant is offline.
   The LAN check tests the running API or checks whether a proposed port is
   available on this PC. In Settings, only **Apply port** changes the listener.
   The cloud check looks for Home Assistant's sign-in prompt without signing in
   or attempting WHAT pairing. In **Home Assistant Web > Connection and Recovery**,
   **Test cloud fallback** checks the separate HTTPS fallback address before saving.
   MQTT checks broker sign-in without subscribing or publishing.
   Reopening **Wizard** from the sidebar loads your
   default home. Choose a different home at the top to review it without changing
   the default. Saved passwords stay hidden. A blank MQTT password keeps the
   existing one for Test and Save when the home, broker host, port, TLS mode
   and username match, even if you change the certificate paths. Select **Clear
   Saved Password** to test without a password and remove it on Save. Uncheck it
   to enter a replacement. Local brokers with TLS off ignore certificate paths.
   To pair another home, use **Overview > Pair This
   PC** or **Settings > Home Assistant
   Installations**. Add or select an installation, choose **WHAT API (Recommended)**
   or **MQTT**, and open its **Pairing** details.
4. In Home Assistant, open **Settings > Devices & services** and configure the
   discovered PC, or choose **Add integration > WHAT**. Match the connection method
   and copy the details shown in WHAT. WHAT API supports local and remote access;
   MQTT uses your configured broker. Keep the private certificate key on the PC.
5. Enable the modules you need, select readings in the sensor browser, and enable
   any required control permissions.

Discovery uses local mDNS/Zeroconf. Use manual pairing when multicast is blocked
by a firewall, router or VLAN. The integration requires Home Assistant 2026.9+.

## Key Features

**Live System Tray and Taskbar Icons**

Keep CPU temperatures, GPU hotspot readings and other sensor values visible while using your PC. Customise the text colour, background and font, replace WHAT's main icons, or add separate icons for individual readings.

![Windows taskbar displaying custom System Tray Icons](documentation/images/whatSystemTray.png)

![Windows taskbar displaying custom App Icons](documentation/images/whatAppIcon.png)

**Hardware and Application Integrations**

Connect Windows, HWiNFO, Core Temp, NVIDIA, BEACN, Voicemeeter, f.lux, Corsair iCUE and Wallpaper Engine to Home Assistant.

**Sensor Browser**

Search and filter your readings, mark favourites, choose what to share, and expand supported controls to adjust them directly inside WHAT.

**PC Controls**

Control supported audio devices, media playback, displays, RGB lighting, wallpapers and Windows actions from Home Assistant.

**Custom Sensors and Commands**

Create sensors from processes, services, files, performance counters, WMI or scripts. Save named commands in WHAT and expose them as Home Assistant buttons.

**Notifications and Text-to-Speech**

Send notifications and spoken announcements from Home Assistant to your PC.

**Home Assistant Web**

Open your dashboard inside WHAT, in a floating picture-in-picture window, as a fullscreen overlay or on your desktop. Configure hotkeys, dashboard zoom and browser settings.

**Multiple PCs and Home Assistant Installations**

Connect several PCs running WHAT to one Home Assistant installation, share one PC with several Home Assistant installations, or combine both. Each PC has its own readings, controls and pairing details. Connections use WHAT API or MQTT.

**Sharing and Permissions**

Choose which readings are shared locally or remotely, and explicitly enable the control permissions your setup needs.

**Connection Monitoring and Diagnostics**

See connection status, time since the last response and live heartbeat traces. Inspect module health, activity logs and detailed PC specifications.

**Built-in Updater and Configuration Backup**

Check for updates automatically in the background and install them from within the installed app, with confirmation before installation. Export and import your configuration for backup or reuse.

**WHAT Desktop**

Put Home Assistant readings and controls on your Windows desktop. Pick a home and an entity to get a widget that follows its capabilities, from a dimmable light to an air conditioner with temperature, mode and fan controls. A single canvas can show a temperature from one house and operate a device in another. Each home decides what the paired PC can view and control. [Set up WHAT Desktop](documentation/DESKTOP.md#home-assistant-widgets)

Already have a dashboard? [Import from a paired home](documentation/DESKTOP.md#import-from-a-paired-home) to choose a dashboard and its tabs, or [paste Lovelace YAML](documentation/DESKTOP.md#paste-yaml-manually). You can also add a single card to a freeform grid. Refreshing a dashboard saves a local backup. Your Home Assistant dashboard stays unchanged.

## Planned features

- Linux desktop app support, with **LHAT** as a tentative name.

## Multiple Home Assistant Installations

Use **WHAT > Settings > Home Assistant Installations** to add, name, edit,
enable, disable or delete API and MQTT connections. Each has separate pairing
details and connects independently. Select the matching installation before
copying its token. Remote API and MQTT pairing can be completed without direct
PC access. See [remote API setup](documentation/REMOTE.md) and
[MQTT setup](documentation/MQTT.md).

## Modules

| Module | Readings and controls |
| --- | --- |
| OBS Studio | Read-only scene, streaming, recording and performance sensors from the local OBS WebSocket server |
| PC connectivity | Adapter, network and connection status plus one-time DNS and ping checks |
| WHAT Desktop | Home Assistant readings and controls, sidebar and fullscreen editors, local document and animated GIF previews, Lovelace import, profiles, Home markers and jump links |
| Windows | System sensors, security status, audio, media, displays, notifications, Dynamic Lighting and optional PC actions |
| HWiNFO | Hardware readings exposed through HWiNFO shared memory |
| Core Temp | Per-core and highest core temperatures, per-core load, clocks and supported voltage/power readings |
| f.lux | Live lighting readings, saved colour targets and optional local or Home Assistant controls |
| NVIDIA | GPU telemetry through NVML, supplied by supported NVIDIA drivers |
| [BEACN](documentation/BEACN.md) | Windows audio controls and saved Live Profile readings on 1.4.5.1, native mixer controls on compatible builds |
| Voicemeeter | Strip and bus levels, routing, gain, mute, EQ and edition-specific mixer controls. Local tools for devices, MIDI, MacroButtons and audio processing |
| iCUE RGB | Supported RGB devices and individual LEDs through the iCUE SDK |
| iCUE Automation | Supported profile, device and Lighting Link controls |
| Wallpaper Engine | Playback, wallpapers, playlists, profiles and wallpaper properties |
| Custom | Process, service, file, counter, WMI and script readings, plus named command buttons |
| Home Assistant Web | Embedded dashboard, desktop/fullscreen/PiP views, hotkey, per-view dashboards, monitor selection, cloud fallback, recovery, audio and site permissions |

Features depend on hardware, installed software and permissions. Module settings
configure discovery, connections and permissions. Use the sensor browser and Home
Assistant for readings and actions.

For Voicemeeter, enable **Modules → Voicemeeter** and select a strip or bus.
The signal meter shows the current level in dBFS. The gain fader sets the
volume adjustment in dB. WHAT shows the routing, processing and EQ controls
available for the channel in your edition of Standard, Banana or Potato.

Expand **Mixer tools** on the PC to assign an audio device, read or write a named
parameter, run a Voicemeeter parameter script, exchange MIDI messages or operate
MacroButtons. The parameter browser includes presets for your edition, and the
address is editable for indexed controls. For audio processing, select any
combination of input, output and main stages. The processing gain applies at
each selected stage a signal passes through. Use **Audio processing status**
to inspect the callback and **Stop audio processing** to end it. Available tools
depend on the installed Remote API DLL, which must match your WHAT build’s
architecture. [VB-Audio Remote API and parameter reference](https://github.com/vburel2018/Voicemeeter-SDK)

Choose the readings to publish in **Sensors**. To operate mixer channel controls
from Home Assistant, enable **Allow Home Assistant Control** in the module and
allow controls for that installation. Cloud connections also require the module’s
cloud permission. The advanced mixer tools run locally on the PC.

Core Temp and HWiNFO are separate monitoring applications. Disabling a WHAT module
does not stop its source application. Core Temp temperatures are normalised to
Celsius; distance to TjMax is a separately named reading. **Highest Core Temperature**
reports the hottest valid core in each CPU's current sample, including when Core
Temp uses distance-to-TjMax mode. See the module guides below for prerequisites and limits.

### f.lux setup

1. Enable **Modules → f.lux** in WHAT and select **Copy URL**.
2. On the same PC, open **Options and Smart Lighting → Connected Lighting** in f.lux.
   Paste the address into **Post to this URL when f.lux changes**.
3. Adjust the f.lux colour temperature to send a reading. In WHAT, open
   **Sensors → f.lux** and choose which readings to share over WHAT API or MQTT.

The default address is `http://127.0.0.1:18768/flux`. If the port is in use,
open **Advanced Connection Settings** in the f.lux module, choose an unused port, select **Apply Port** and copy the updated URL into f.lux.

By default f.lux sends changes only. To detect a stopped feed and refresh the
readings after WHAT restarts, enable one-minute updates in f.lux and **Expect
Updates Every Minute** in WHAT. WHAT warns if the first update has not arrived
after three minutes. If the feed later stops for three minutes, WHAT marks its readings unavailable.

WHAT displays **Colour temperature** (`ct`) in kelvin and **Relative brightness**
(`bri`) as a percentage. Brightness is the level f.lux sends to connected lights.
A value of 100% can coexist with a dimmed monitor. To change the monitor's
own brightness, open **Modules → Windows → Displays** and enable
[DDC/CI monitor controls](documentation/DISPLAYS.md#brightness-contrast-and-input-source). [f.lux LAN API details](https://forum.justgetflux.com/topic/4093/api/8)

Some versions, including f.lux 4.150, also send **Hue colour temperature** (`huect`)
in kelvin and **Unit fade** (`unitfade`). WHAT preserves the raw fade value from
0 to 1 because f.lux has not publicly documented its exact meaning.

#### Extended Controls (Experimental)

With f.lux 4.150 running in your Windows session, enable **Extended Controls
(Experimental)** under **Modules → f.lux**. Expand the section to see the saved
day, evening and bedtime colour targets. These are schedule settings in kelvin.
Use the **Colour temperature** sensor for the current lighting reading.

Choose **Allow Control from WHAT** for buttons in the Sensor Browser, **Allow Home Assistant
Control** for buttons on the paired PC’s f.lux device in Home Assistant, or both.
Home Assistant commands work over the WHAT API and MQTT. Enable **Allow Control
over Cloud Connections** if those commands should also work on connections
configured with cloud scope. Each control permission starts off.

In **Sensors → WHAT Windows**, search for **f.lux extended** and expand the
f.lux group. Each action has a writable row you can add to favourites.
Expand a row and press its button to run the action. The temperature and
brightness readings stay read-only.

**Warmer** and **Cooler** adjust the active saved schedule target. **Dimmer** and
**Brighter** step the display brightness. The other three buttons toggle a
one-hour pause, Darkroom or Grayscale. A second press can reverse the first.
Darkroom can display a confirmation in f.lux. WHAT reports whether it sent the
request. f.lux’s lighting feed reports observed readings separately.

For an exact schedule temperature or a preset, select **Open f.lux Settings**
in the Sensor Browser. Movie mode is available in f.lux’s own menu. WHAT checks the running
version before enabling its experimental buttons. After updating or starting
f.lux, select **Refresh** under **Modules → f.lux → Extended Controls** to check again.

## Connections and sharing

The recommended WHAT API connection uses authenticated TLS WebSockets. Optional remote
access uses your Home Assistant HTTPS address, including Nabu Casa. Both ends
must permit remote access.

MQTT uses your broker and HA's MQTT integration. Configure it under
**Settings > Home Assistant Installations**. Keep the existing WHAT integration entry when switching
transports so entity IDs and history remain associated with the PC.

Each reading has Local and Cloud sharing choices. Module permissions control
which actions HA may perform.

To reduce history volume, open **Settings → Home Assistant Installations →
Sensor Updates** and choose **Balanced** or **Efficient**. New profiles start
on Balanced. Upgrades keep your current rates. You can [tune individual
readings](documentation/USER-GUIDE.md#sensor-updates) without slowing down
Desktop widgets or tray icons. **Diagnostics → Sensor Publishing** shows
which sensors send the most changes.

## Taskbar and system tray

Open **Taskbar** in the sidebar or tray menu. The first two entries are
**WHAT app icon** and **WHAT system tray icon**. Each can use the WHAT logo, a
custom image or a sensor reading. Use **Restore WHAT logo** to reset either one.
Changing the app icon affects the running window, not installed or pinned shortcuts.

**Add system tray** creates extra readings beside the clock. Select several
readings at once, or right-click a sensor in the browser and choose
**Add to system tray**. Each icon shows a compact value, with the full reading
and units in its tooltip. Windows may initially put new icons in the overflow.

**Add app icon** creates a separate taskbar button. Clicking it opens WHAT's
Taskbar page. These buttons exist while WHAT is running and cannot be pinned as
independent applications.

WHAT supports 32 extra tray icons and 16 extra taskbar icons. Sensor icons have
font, text colour and background opacity controls. Settings and custom images
are saved across restarts. Unavailable readings show a dash instead of a stale
value. Icons are local to this PC and do not select readings for HA.

## Startup, updates and backup

Under **Settings > Startup**, choose whether WHAT starts at Windows sign-in,
starts minimised, and shows a brief startup notice. Closing the window hides it
to the tray; **Quit WHAT** exits it. Tray connection actions follow the selected
HA API or MQTT transport.

Use **Settings > Application updates** to check releases. Beta updates are off
by default. **Choose release** supports upgrades and confirmed downgrades.
Installation requires the packaged edition; portable and Qt Creator builds can
check releases. See [Release and update details](documentation/RELEASE.md).

Use **Settings > Configuration backup** to preview, export or import settings.
The export excludes passwords and pairing identity. Imports apply on the next
start. Back up the full profile before downgrading. See
[Configuration backup](documentation/CONFIGURATION.md).

## Diagnostics

Activity Log, Live Diagnostics and Logging and Crash Reports open as collapsible
sections. The open log uses the available reading space. Collapsed views stop
formatting text; collection continues. Pause or select text to hold a snapshot.

The Diagnostics page can prepare a report for review, copying or saving. Optional
local logging records redacted activity, version/health snapshots and native crash
reports. Memory dumps are a separate opt-in and can contain private data.
Nothing is uploaded automatically. See [Diagnostics](documentation/DIAGNOSTICS.md) for
file limits, redaction and crash-report limitations.

The Specs page collects a cached hardware summary in the background. It includes
GPU memory and type, RAM slots and transfer rates, drive media and bus types,
Windows feature version and build revision, display scaling/HDR/colour depth,
network link speeds, BIOS/boot/Secure Boot/TPM details and battery capacities
when present. Refresh shows progress and the last collection time. Fields that
Windows or the driver cannot provide are marked unavailable. The report excludes
serial numbers, account names and network addresses.

## Build from source

Use Qt 6.11.2 MSVC2022 64-bit with Visual Studio 2022 17.14+ or Visual Studio 2026.
Install the Windows SDK and native Windows Python 3.12+. The release scripts
prepare the pinned OpenSSL SDK for each target architecture on the first build.

```bat
scripts\Build-Release.cmd
```

Run this from the Windows repository. It builds and tests the app and Windows
helper, then prepares a portable runtime. No signing identity is needed. To run it
from PowerShell after a successful build:

```powershell
$build = Get-Content ./build/latest-release.json -Raw | ConvertFrom-Json
& (Join-Path $build.runtime 'WHAT.exe')
```

The checkout can live in any directory. Tool locations are detected or configured
in the ignored `release.local.json`; relative paths in that file start at this
repository. The first build downloads dependencies. See the
[release guide](documentation/RELEASE.md) for prerequisites and Qt Creator setup.
`Build-All.cmd` requires PowerShell 7 and a signing identity, and runs the same
validation stages as GitHub. Use `-Clean` for a fresh compilation directory.
It builds x64 and ARM64. On x64 it
creates signed installers for both architectures. x64 runs its runtime tests;
ARM64 is cross-compiled and packaged with runtime testing marked as pending.
Use `Build-All.cmd -Architecture x64` for x64 only. Each run saves a compilation
summary to `build/compilation-report.md`, including errors, warnings, stage timings,
output paths and runtime-test status. Full logs and previous reports are retained.

The C++ style is defined in `.clang-format`. QML uses Qt's formatter with four-space
indentation. Keep one statement per line and explain ownership or ordering where
it is not obvious from the code.

## Source layout

`qml/Main.qml` owns the window and connects pages and prompts. The UI is split into:

- `qml/pages/`: one file per sidebar page, including `TaskbarPage.qml` for both kinds of icon.
- `qml/modules/`: each module's settings, plus module status and polling helpers.
- `qml/controls/`: shared buttons, fields, checkboxes, sections, scrolling and `Theme.qml`.
- `qml/dialogs/`: application prompts, each with explicit inputs and action signals.
- `qml/components/`: larger reusable pieces such as navigation, device controls and visual effects.

Pages receive their controller and other inputs through properties. They emit signals
for navigation and prompts instead of reaching into another file's IDs. `ModuleSection.qml`
is a toggleable settings subsection used by Windows and iCUE; `WindowsSettings.qml`
contains the Windows module's settings. `WHAT_QML_FILES` in CMake lists resources once
for both the app and its UI tests.

GUI colours, text sizes, spacing and control heights come from `Theme.qml`.
Use the shared controls instead of styling a Qt control again inside a page.
Controls have square corners, with 36 px standard and 28 px compact heights.
Use the compact variants in dense lists. Lists and sections use separators;
inputs and popups have outlines. Keyboard focus uses `visualFocus` so mouse
clicks do not leave a focus border. `GlassDialog` supplies the common prompt
header, glass background and backdrop, with `PromptButtons`
for standard dialog actions. Pass the window's content surface as `backdropSource`.
Keep new modal prompts in `Main.qml`'s `webModalOpen` binding so the native
WebView2 surface stays hidden while a prompt covers it.
Keep row delegates light: no per-row blur, shadow or layer effects.

C++ headers describe threading, ownership and asynchronous completion where callers
need to know them. Comments inside methods explain required ordering and reasons for
guards. Simple getters and setters do not need comments that repeat their names.

## Guides

- [User guide](documentation/USER-GUIDE.md), [Installation](documentation/INSTALLATION.md)
- [Remote access](documentation/REMOTE.md), [MQTT](documentation/MQTT.md), [Protocol](documentation/PROTOCOL.md)
- [Displays](documentation/DISPLAYS.md), [NVIDIA](documentation/NVIDIA.md), [BEACN](documentation/BEACN.md)
- [iCUE](documentation/ICUE.md), [Dynamic Lighting](documentation/DYNAMIC-LIGHTING.md), [Wallpaper Engine](documentation/WALLPAPER_ENGINE.md)
- [Notifications](documentation/NOTIFICATIONS.md), [Input controls](documentation/INPUT.md)
- [Configuration and backup](documentation/CONFIGURATION.md), [Diagnostics](documentation/DIAGNOSTICS.md), [Windows security](documentation/WINDOWS-SECURITY.md)
- [Building and releasing](documentation/RELEASE.md), [Rebuilding libraries](documentation/REBUILDING.md), [Integration contract](documentation/INTEGRATION-CONTRACT.md)
- [WHAT logo](documentation/LOGO-ASSETS.md), [Module artwork](documentation/BRAND-ASSETS.md)
- [Third-party notices](documentation/licenses/THIRD-PARTY.md), [Redistribution notes](documentation/REDISTRIBUTION.md)

## Licence

WHAT is [LGPL-3.0-or-later](LICENSE), as declared in [COPYRIGHT](COPYRIGHT).
[COPYING.GPL-3.0](COPYING.GPL-3.0) supplies the GPL terms incorporated by LGPL v3.
Third-party software and artwork retain their own terms; see [component notices](documentation/licenses/THIRD-PARTY.md) and
[artwork sources](documentation/BRAND-ASSETS.md).

WHAT is an independent project. It is not affiliated with or endorsed by Microsoft,
NVIDIA, HWiNFO/REALiX, Corsair, BEACN, the Wallpaper Engine developers or Home
Assistant. Product names and logos belong to their respective owners.
