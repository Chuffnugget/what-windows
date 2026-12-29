# Settings and configuration backups

## Local settings

WHAT stores its live profile in `settings.yaml`, using QSettings with a YAML backend.
The startup log shows its location. Window state, module permissions, pairing identity,
tray icons, display recovery data and updater preferences all use this file. Existing
background saving and atomic file replacement are retained.

On Overview or the Modules page, drag the dotted grip beside a module to change its
position. Both pages use the same order.
You can also focus the grip and press Alt+Up or Alt+Down. The order is saved under
`ui/module_order`, restored on startup and included in configuration backups.

On first startup after upgrading, WHAT converts `settings.ini` and renames the original
to `settings.ini.migrated` after checking the YAML. A queued configuration import is
moved too. The archived INI is never used as a fallback. Once converted, a missing or
invalid YAML file stops startup with an error instead of resetting the profile.

Quit WHAT before editing the file. It uses normal YAML mappings and lists under the
`settings` key; slash-separated names are QSettings groups. Keep `format: WHAT settings`
and `version: 1`. WHAT rewrites the file when saving, so custom comments are not retained.
Binary values use YAML's `!!binary` notation. Pairing tokens and MQTT passwords keep
their existing Windows account protection; changing the file format does not decrypt them.

WHAT saves discovered sensor names and metadata in `settings.yaml.catalog.jsonl` beside the profile. Live readings are collected again after startup. Older profiles move their embedded catalogue into this file after the first successful cache write. A missing or damaged cache is rebuilt from the sensors as they report.

When a network adapter is missing from two complete Windows scans in a row, WHAT
retires its shared readings from the browser and stops publishing them. A disconnected
adapter still counts as present. Favourites and readings used by icons or Desktop
widgets stay in the catalogue. Failed scans do not count towards retirement.

The profile remembers each retired reading's selection and publishing settings.
If the same adapter returns, its readings resume with their previous Local and
Cloud permissions. Readings you unshared stay unshared. To remove old registrations
from Home Assistant, [review unshared entities](USER-GUIDE.md#review-unshared-entities).

The local file contains private identity and cached data. Use **Export Configuration**
for a portable backup that omits those values. A complete profile backup should also
include the other files in the profile directory, such as its TLS identity.

## Import and export

Open **Settings > Configuration backup** to export a `.yaml` file or import one. Imports are previewed before you confirm them. Large previews are limited to 64 KiB and explicitly ask you to review the full file in a text editor. Nothing is uploaded.

1. Choose **Export configuration** and save the file somewhere private. WHAT protects its active settings, pending import, rollback files, identity and Desktop layouts from export. Choose a separate folder for your backups.
2. To restore, choose **Import configuration**. The preview shows what WHAT will queue with the current checkbox selection. It omits comments, retired settings, legacy certificate paths and local document links. It adds any default sensor sharing policies needed by older backups.
3. Tick **Also Restore Modules, Permissions, Shared Sensors and Connections** to include those settings. Review the updated preview before continuing. Leave it unticked to preserve your modules, permissions, shared sensors, LAN port, broker and remote connection settings. A matching default home can still be selected. If the file contains only settings that need consent, the import button stays disabled until you tick the box.
4. Choose **Import on next start**, then quit WHAT from its tray menu and reopen it. Closing the window only hides it and does not apply the import. Settings listed in the import replace their saved values; other settings remain unchanged.

Only one import can be queued. Confirming another replaces it. Use **Settings > Configuration backup > Cancel Pending Import** to remove a queued copy without changing the original file or your current settings. A busy backup operation must finish before you can cancel.

WHAT validates the file before queuing and again before applying it. The result appears under Configuration backup on the next start. Invalid or locked requests leave the current settings unchanged. Close any program holding the file and restart WHAT to retry, or cancel the pending import. A successful import leaves the queue before the settings change, so the same request cannot silently replace the rollback copy on a later start.

## What is included

- Module enablement, collection options and Home Assistant control permissions (restored only with the permissions checkbox). This includes the individually opt-in audio, camera activity, printer, update, desktop, location and Bluetooth sources.
- Live audio sensor update interval (200 to 2000 ms, default 500 ms).
- Selected sensors, per-sensor Local/Cloud/Fast update policies and favourites. The sensor browser starts each session with its categories collapsed.
- Sampling intervals, the [publishing preset and per-sensor overrides](USER-GUIDE.md#sensor-updates), startup presentation, animation timings and update preferences.
- Main and extra system tray/app icons: sensor assignments, custom images, colours, fonts and WHAT Desktop click actions.
- Valid Home Assistant remote addresses and MQTT broker host, port, TLS choice, scope and username.

When restoring permissions, a selected sensor without an explicit sharing policy in an older backup resets to Local only with Fast off. This replaces any previous Cloud choice for that sensor on the destination PC. Leaving permissions unchecked preserves the destination’s selection and sharing settings.

Other defaults that have never been explicitly saved may be absent. Sensor IDs refer to the original hardware. Importing onto another PC does not recreate hardware or guarantee that all saved sensor IDs exist.

## What stays private or local

Wizard review history, the OBS password and one-time network check results
stay local. Module enablement, the OBS port and monitoring intervals can be
included in an export. Desktop document viewers keep their positions but
require a new file selection after import. Their local file references and
document contents are excluded. A linked document's title resets to
**Document** in the shared copy.

The file excludes passwords, pairing tokens, device identity, TLS keys, signing identities, certificate/key paths, executable paths, live readings and diagnostic caches. Windows sign-in registration, saved display layouts and iCUE LED-group definitions are not migrated. This is a portable settings export, not a complete profile clone.

Imported Home Assistant installations start disabled. For each imported MQTT installation, enter the broker password and select any local certificates it needs before enabling it. Existing installations with matching IDs keep their WHAT pairing tokens. A new PC needs its own pairing.

When editing an installation locally, changing the broker hostname, port, TLS setting or username clears the previous account’s saved MQTT password. You can enter the replacement password in the same edit.

The YAML is **unencrypted**. Keep it private. It can contain addresses, usernames, sensor names and the complete content of your Desktop dashboards, including URLs, notes and action parameters you pasted. Review these before sharing a file.

Before applying an import, WHAT saves `settings.yaml.before-import` beside the current settings. That rollback copy contains the original local profile settings, including Windows-protected credential blobs, and must remain private. For rollback, quit WHAT, remove any pending `settings.yaml.import.yaml`, and restore the backup as `settings.yaml` on the same Windows account. Keep a separate copy before replacing either file.

## File format

Schema version 1 uses a deliberately limited YAML 1.2 format, with JSON flow syntax for values. Keep the three header lines in order and quote setting names. Arrays and objects are written on one line; strings use JSON double quotes and escaping. Comments and blank lines are accepted. General YAML features such as aliases, tags, block strings and unquoted strings are not supported. Unknown settings, duplicate names, invalid types, out-of-range values and files over 32 MiB are rejected.

```yaml
format: "WHAT configuration"
version: 1
settings:
  "start_minimised": true
  "ui/timing/panels": 180
  "favourites": ["example_sensor_id"]
```

Prefer editing a WHAT-generated export so the setting names match this version. Re-importing changes only the listed supported settings. Export/import work runs on a worker thread; the queued settings merge occurs during startup before modules and connections are initialised.

## WHAT Desktop profiles

The full configuration export embeds all Desktop profiles, the current/default
selection, and widget collapse states. A full import replaces the Desktop profile
collection after validation and retains a local `desktop.before-import-*` backup.
Each layout can use up to 16 MiB. The full export, including other settings,
must fit within 32 MiB. If it exceeds that size, export layouts individually.
Use Desktop’s **Export Profile** / **Import Profile** actions to share a single
`.whatdesktop` layout without other WHAT settings. Importing one layout adds it
under a new name if needed; it does not replace or activate an existing profile.
