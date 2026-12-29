# Diagnostics and bug reports

Open **Diagnostics > Prepare bug report**. Formatting runs on a worker thread.
Use **Refresh report** for a new snapshot, review the preview, then copy or save
it. Exports are plain text. WHAT does not upload them or enable ongoing logging
when you prepare a report.

The live view covers Windows, HWiNFO, Core Temp, f.lux, NVIDIA, BEACN, iCUE RGB,
iCUE Automation and Wallpaper Engine. It shows worker activity, recent sample
ages, collection and control permissions, and local/cloud sensor selections.
Connection details list each installation's type, enabled state, control permission
and authenticated connection state. Debug messages identify the installation. Selected counts include unavailable sensors;
disabled modules do not publish.

App, driver and SDK versions come from cached module state, executable metadata
and Windows installation records. Installation checks run in the diagnostics
worker and are cached for up to a minute. A missing version is shown as
"Not reported". Shared-memory and API versions are labelled separately from
application versions. Windows components use the Windows and WHAT versions.

## Sensor publishing

Expand **Diagnostics → Sensor Publishing** and select one installation or all
installations. The figures cover up to the last minute. Compare similar periods
of PC activity before and after changing [Sensor Updates](USER-GUIDE.md#sensor-updates).

- **Changes / sec** counts changes sent per connection. A change sent to two
  homes counts twice in the combined view. Initial sync is listed separately.
- **Estimated / day** projects the current rate over 24 hours. Home Assistant
  Recorder can store a different number of rows. WHAT does not query its database.
- **Changes held** counts distinct numeric changes delayed or filtered by the
  publishing rules. Rechecking an unchanged pending value adds nothing.
- **Payload / sec** counts outgoing sensor-frame data including initial sync
  and keepalives, before transport overhead.

The rankings show the five most active sensors and totals by module. Hover
over a sensor to see its WHAT ID.

## Recorder exclusions

In Home Assistant, open **Developer tools → Actions → WHAT → Generate Recorder
exclusions** as an administrator. Select WHAT sensors or binary sensors and
run the action. It returns YAML using the current entity IDs. It makes no
configuration changes.

Review the result before merging it into your existing `recorder.exclude.entities`
list. Avoid a second `recorder:` block. Excluded entities still update live, but
new history and graphs that rely on Recorder can have gaps. Excluding an entity
does not reduce network traffic or erase its previous history.

## Report contents

Reports include versions, module and connection state, collection intervals,
worker errors, HWiNFO memory health, and cached GPU, iCUE and display inventory.
The sensor tree shows availability, units and sharing state. Reports also include
recent activity with private operation details omitted. Preparing a report does
not enable disabled modules or refresh their cached inventory.

Sensor values, command input and output, notification content and arbitrary
settings are excluded. Only approved numeric and boolean settings are included.
The report masks known pairing secrets, PC identity, configured broker accounts
and hosts, profile paths and common credential fields. It also masks common URLs,
IP addresses, email addresses, UUIDs and serial-like codes.

Custom labels can contain personal text that the redaction rules do not recognise.
Review the report before sharing it. The live views, their copy and save buttons,
and terminal output can expose private details. Use the prepared report for bug reports.

## HWiNFO connection problems

Overview and Modules > HWiNFO show the specific reader failure. Diagnostics keeps
the underlying operation, Windows error code and shared-memory header details.

| Message | What to check |
| --- | --- |
| No running HWiNFO process detected | Start HWiNFO and its sensor monitoring. |
| HWiNFO running, shared memory unavailable | Open Sensors and enable Shared Memory Support. A running summary window alone is insufficient. |
| Windows denied access | Check that WHAT and HWiNFO use the same Windows account and compatible permission levels. |
| Shared memory found, reading lock unavailable | HWiNFO may be starting or stopping. Restart it if the message persists. |
| Shared memory busy | HWiNFO is updating its data. WHAT retries automatically and retains a previous sample until it becomes stale. |
| Waiting for the first sample | The mapping exists, but HWiNFO has not published a sample yet. |
| Connected, but no sensors or readings published | Open Sensors and check monitoring is enabled. An empty catalogue is not reported as healthy. |
| Home Assistant sharing limit | The Sensor Browser keeps discovering local readings regardless of how many you select. Each API or MQTT connection sends up to 10,000 readings after applying its sharing permissions. If you select more than 10,000, your selections remain saved. Entity cleanup resumes when Home Assistant can receive the complete selection. |
| Stopped publishing | Reopen Sensors and check Shared Memory Support. This does not prove that a licence limit expired. |
| Stale readings | No new sample is arriving. Resume sensor polling, reopen Sensors or restart HWiNFO. |
| Unsupported format or invalid data | Restart HWiNFO and check for WHAT/HWiNFO updates. Diagnostics contains the format or bounds failure. |

An absent mapping cannot reliably distinguish Sensors not being started from
Shared Memory Support being disabled. WHAT reports the observed state and both
checks. Sensor monitoring can remain minimised, as described in the
[HWiNFO troubleshooting guidance](https://www.hwinfo.com/forum/threads/shared-memory.2171/).
The [free-edition sharing limit](https://www.hwinfo.com/licenses/) is another possible
cause of sharing stopping; WHAT does not assume it is the cause.

To avoid stopping monitoring by accidentally closing Sensors, enable **Settings >
General / User Interface > Minimize Sensors instead of closing** in HWiNFO.
This [option recommended by HWiNFO's author](https://www.hwinfo.com/forum/threads/please-add-toggle-to-disable-shortcuts-to-close-hwinfo.7937/)
does not prevent crashes or keep HWiNFO running after you deliberately exit it.

Process detection runs on the HWiNFO worker, at most once every five seconds while
the mapping is absent. It does not add process scans to healthy sensor polling.

## Local logging

Open **Diagnostics > Logging and Crash Reports**, then enable
**Save diagnostic and crash logs locally**. The folder
contains these files:

| File | Contents and limits |
| --- | --- |
| `activity.log` | Redacted activity from WHAT and WindowsHelper, with module, process, PID, thread and severity. Stops at 4 MiB and rotates to `activity.previous.log` at the next logging session. |
| `session-*.log` | Version and health snapshots. Five files are retained, approximately 256 KiB each. |
| `crash-*.txt` | Native exception code, faulting module, stack addresses, build version, process and thread. Startup cleanup retains recent reports. |
| `crash-*.dmp` | Optional memory dumps. Disabled by default and controlled separately from logging. |

Logging settings apply to running helpers through policy files that WHAT keeps
open for the session. WHAT checks for leftover files at startup. If a change
fails, check the warning under **Logging and Crash Reports** and the folder
permissions. Turning logging off stops new records, clears permission to save
memory dumps and keeps existing logs. After turning logging back on, enable
dumps separately on the PC if needed. Home Assistant cannot enable dumps.
Nothing is uploaded automatically.

Activity writes and session disk flushes run on background workers. Session writes
are ordered and limited to 256 KiB, including queued data. Shutdown gives accepted
writes a bounded period to drain. Sensitive operation text is omitted, common
addresses and identifiers are redacted, and numeric failure codes are retained.

## MQTT testing

Debug builds automatically show `MQTT debug:` lines in Qt Creator's Application
Output and WHAT's Diagnostics activity log. In an installed Release build, enable
**Save diagnostic and crash logs locally** before switching connections. This
also saves the trace in `activity.log`. No separate logging setting is needed.

The trace records safe connection settings, broker error codes, subscription
confirmation, protocol authentication and the active MQTT/API routes. It records
the first submitted sensor snapshot and the first Home Assistant application
reply, then reports cumulative traffic totals every 15 seconds while connected
and when disconnecting. Totals restart on a connection attempt or when tracing
is enabled.

`full` and `delta` count sensor frames. `requests` counts signed incoming control
requests; `result_ok` and `result_no` count their outcomes. `app_replies` and
`round_trip_ms` measure Home Assistant's application replies, independently of
sensor publishing. An age or round-trip value of `-1` means no response yet.
`write_completions` only means Paho finished the local QoS 0 write. It does not
prove that Home Assistant received it. Invalid messages are counted by reason,
with only the first occurrence logged individually, to avoid flooding the GUI.

Broker addresses, account names, certificate paths, pairing material, session
identifiers and message bodies are excluded from this trace. It runs on the
network worker and does not format individual sensor values for logging.

For a test, keep the existing local connection while saving MQTT settings, switch
to MQTT, change a shared reading and try an allowed control, then switch back to
Home Assistant API. Look for subscription confirmation, accepted protocol
authentication, a full snapshot, application replies and the route counts
changing. If handover stalls, enable debug logging for WHAT in Home Assistant's
integration menu too. See [MQTT setup](MQTT.md) for pairing, scope and broker ACLs.

## Crash reports and memory dumps

**Memory dumps can contain credentials and other private memory.** Enable them
only when needed, and review where you send them. Text-report redaction does not
apply to memory dumps.

Crash reporting runs in the faulting process and may fail after force-termination,
fail-fast, severe heap or stack corruption, or a hang. WHAT does not take automatic
hang dumps. The parent also records helper exits and timeouts.

If a dump cannot be written, the text report and activity log include the failed
operation and its Windows error code. Temporary partial-read failures are retried
up to three times; permanent errors are reported immediately. Incomplete dumps
are removed so they cannot be mistaken for usable crash reports.

Native stack addresses need matching build symbols to resolve function names and
line numbers. A module label identifies the reporting component; it does not
establish the cause of the crash.

## Capturing a freeze

For a repeat freeze, run `scripts/Watch-WhatHang.ps1` from a source checkout while
WHAT is running. Find its process ID with `Get-Process WHAT | Select-Object Id, Path`,
then pass that ID to the script:

```powershell
.\scripts\Watch-WhatHang.ps1 -ProcessId 1234
```

Replace `1234` with WHAT's actual process ID. The script watches that one process
for up to 60 minutes, including when its window is hidden. After at least 10 seconds
of failed UI probes, it saves a thread-stack dump and resource log under
`build/diagnostics/hangs`, then stops. Leave WHAT frozen for about 15 seconds before
using End Task so capture can complete. Closing WHAT also stops the watcher.

The script leaves WHAT running, changes no settings and uploads nothing. Dumps
can contain private memory and are not redacted. Use `-Minutes` to change the
watch period or `-OutputDirectory` to choose another output folder. No dump is
created if the app stays responsive.
