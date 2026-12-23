# WHAT Protocol v2

## WHAT Desktop reverse channel

Both peers advertise `desktop_v1` during authentication. The integration sends
`desktop_ready` after selecting the active route for this PC. WHAT then sends
`desktop_request` messages for catalogue searches, subscriptions, details and actions.
Each request has an ID. A `desktop_result` completes that request and subsequent
`desktop_states` messages carry the active subscription ID. Each installation has
its own subscriptions, in-flight requests and route lifetime. Route changes discard
old results and refresh state. An action with a lost acknowledgement is never retried
automatically.

On a local WHAT API route, integration 0.0.10 or later advertises `camera_stream: true`
in `desktop_ready`. A `camera_open` request carries the entity `binding` and
integer `fps` (5, 10, 15, 24 or 30). The integration checks the grant and
entity identity before opening and again before sending each frame.
The PC never supplies a stream URL. Cloud and MQTT routes use still images.

Each `desktop_camera` message carries the open request's `id`, an increasing
positive integer `seq` and a JPEG data URI in `image` (at most 220,000 JPEG
bytes, 960 × 540). Allow two open cameras and two outstanding frames per
camera. To release one frame, send a `camera_ack` request with a fresh ID,
`target` set to the open request ID and the delivered `seq`. It has no reply.
The integration retains only the most recent source frame during a pause.
A `cancel` request targets the open ID. Disconnecting releases all streams.
An unsuccessful `desktop_result` on the open ID ends the stream. On
`stream_unavailable`, the tile can use still images. On `forbidden`, discard
all frames. Each route negotiates capabilities independently.

Starting in companion 0.0.11, a cancelled camera releases its request slot
immediately. The replacement can wait up to six seconds for the outgoing
reader to stop. At most two providers run at once. The Windows client
allows 20 seconds for setup and 15 seconds between frames. A temporary
capacity failure uses `busy`. The tile can show snapshots while it retries
at intervals starting at 1.5 seconds and doubling up to 30 seconds.

A pending PC publishing-policy update still blocks commands and telemetry.
The authenticated, active Desktop peer can deliver its one-time readiness
message, responses and frames during that interval. Camera acknowledgements
may drain across this change if they are the only queued writes. If any
other messages remain buffered, WHAT closes the socket to discard data from
the previous policy. Changing the installation or pairing identity invalidates
that channel. Companion 0.0.12 preserves the
Desktop grant revision across a coordinator update of transport settings
alone. A real grant change invalidates outstanding reads and queued actions
even if the previous permissions are immediately restored.

The catalogue `search` request can include `continuous: true` with the usual
offset and limit. Integration 0.0.6 can reuse the ordered entity and registry
IDs for a matching general search for up to 30 seconds. Offset zero starts a
fresh search. The server still checks identity, filters and sharing for rows it
returns. Scrolling grants no access to an earlier state or permission. Older
servers can ignore this hint.

Starting with integration 0.0.12, a change to a result or filter that
invalidates a continuous batch during collection or delivery can return
`code: busy`. Retry the same offset. Only advance by the number of rows
in a successful response, since the message size limit can shorten a batch.

For a device card, `device_id` limits the results to shared entities belonging
to one Home Assistant device. Use a 32-character lowercase hexadecimal device
ID. A successful result includes the same ID as `device_filter`. The client
discards missing or mismatched filters to avoid showing an unfiltered list
from an older integration. Device searches do not reuse the scrolling index.

For an `action`, `camera_open` or `detail` request bound by entity name alone, WHAT can send
`expected_registry_id` alongside `binding`. This is the registry ID seen when
the request was created. An empty string means the row had no registry entry.
Home Assistant checks for a mismatch on arrival and rechecks the original
identity before dispatch or detail delivery. It still resolves the name and
checks the current grants. The extra field cannot grant access or redirect
a request to a renamed entity.

Older clients can omit the field. In that case the integration can detect
changes only from receipt onward. Older integrations ignore the field. If
neither device has a registry entry, a reused name alone cannot distinguish
the two devices.

When a widget changes its subscription, WHAT keeps accepting updates under the
previous ID until Home Assistant acknowledges the replacement. It retries a
timed-out subscription with backoff. When the last widget closes while a
subscription is in flight, WHAT still sends an empty binding list to release
the installation's listeners after the previous request is acknowledged.

Large initial subscriptions span several frames. The first frame is a
`desktop_result` and subsequent chunks are `desktop_states` with the same ID.
The integration sends `snapshot_complete: true` on the last chunk, including
single-frame replies. WHAT retains readings between chunks. Older integrations
omit the marker and send an explicit unavailable row for revoked entities.

Integration 0.0.12 adds `state_present: false` when a shared entity still
exists in the registry but has no state in Home Assistant. A state such as
`unknown` or `unavailable` can be present even with `available: false`.
A failed lookup may echo the requested ID without a domain. WHAT excludes
both absent states and failed lookups from visibility checks and entity
filters. A fresh local sample from a verified PC binding supplies a state
until that sample expires or the binding is revoked.

For readings published by this paired PC, Home Assistant can return `local_pc`
and `local_reading_id` after checking the entity registry and this PC's access.
Once a local sample is available, WHAT can send `prefer_local: true` for that
binding. Home Assistant still reports changes in identity or access. WHAT requests
remote values again if the local source stops or a widget needs HA attributes.

Home Assistant checks the grants belonging to the paired PC for every operation.
Entity bindings use the Home Assistant registry ID when available. A saved action
references an administrator-defined preset with fixed targets and arguments. Both
peers continue ordinary telemetry if either side lacks this optional capability.

A Desktop catalogue search accepts an optional `area` registry ID and `domain`
entity type. Its result includes `total` matching entries, `shared_total` entries
available to that PC before filtering, and the areas and domains it can browse.
`view_mode` indicates whether the PC can view all entities or a selected list.
The integration applies the PC’s pairing access mode before exposing or executing
actions. By default a PC can operate shared entities. A view-only or restricted
pairing receives only its permitted actions. Clients can use ordinary text search
when an older integration omits the filter choices.

## Transports and timing

Direct and MQTT transports share the v2 entity protocol below. MQTT adds an authenticated outer envelope and per-session topics without creating MQTT Discovery entities. WHAT removes the internal `_publishing`, `_default_scope`, `_delivery_preset`, `_normal_ms`, `_fast_ms` and `_event_ids` fields before serialization. Scope filtering and rounding happen before per-peer delta comparison. See [MQTT protocol and setup](MQTT.md).

Peers negotiate `command_deadline_v1` in auth/hello. Commands then carry
`deadline_ms`, relative to this authenticated session, instead of a Unix expiry.
Both sides use monotonic clocks. Each transmitted snapshot or delta includes
`session_ms`, sampled from the PC's command-session clock immediately before
serialization. Home Assistant re-anchors its deadline calculation from that sample,
preventing frequency differences from accumulating over a long connection. Transit
time reduces the available deadline rather than extending it. Peers that omit the
sample retain the initial handshake anchor.
The PC rejects expired deadlines and deadlines more than 60 seconds ahead and still
rejects duplicate IDs. Old peers retain the checked `expires_at` field and need
synchronised clocks. Update both WHAT and the integration for relative deadlines.

Snapshots and deltas also include `sent_at`, the PC's Unix time in seconds at
transmission. Notification-action freshness compares this with the event's PC
timestamp, not Home Assistant's wall clock. Deduplication uses Home Assistant's
monotonic arrival time and survives transport handovers. The first snapshot after
integration startup establishes a baseline without replaying stored actions.

Remote commands require authentication and the corresponding module permissions.

## Authentication and snapshots

Use compatible Windows app and integration builds. Protocol v1 is not supported.

Local WHAT API connections use TLS 1.2+ WebSockets (`wss://PC:48765/`). Home Assistant initiates connections and
pins the manually copied SHA-256 certificate fingerprint BEFORE sending the
random 256-bit token. Normal Windows profiles encrypt the token/private key with
DPAPI. Pairing secrets are not sent over plaintext WebSockets. Remote commands
require the applicable WHAT permissions.

Authenticate within five seconds:
`{"type":"auth","protocol":2,"token":"<64 hex characters>"}`.
The server sends `hello` (protocol, device_id, name, app_version), then a full snapshot.
WHAT filters numeric changes using the PC's publishing preset and per-sensor
overrides before comparing each connection's state. Events for the affected
sensor and changes in availability go through immediately. The configured
1 to 300 second interval is a heartbeat. Maximum eight clients.

Snapshot fields:
- `type: snapshot`, `protocol: 2`, `device_id`: persistent PC UUID.
- `healthy`: HWiNFO freshness only; never global PC/Windows availability.
- `hwinfo_enabled`: user source setting; false is not a HWiNFO problem.
- `windows_healthy`: background Windows collector has completed recently.
- `status`: HWiNFO state or a disabled explanation.
- `sample_time`: snapshot Unix time; `sample_age`: HWiNFO age, or -1.
- `publish_seconds`, `license`: self-reported unknown/free/pro, `sensors`: list.

Each selected reading has `id`, `source` (windows/hwinfo), `group`, `name`, `unit`,
legacy integer `type`, `kind` (number/text/binary/timestamp/image), `available`, `value`,
and optional `state_class` (empty/measurement/total/total_increasing).
Reading IDs contain 1 to 512 characters in snapshots, selections and delta removals.
Numbers must be finite; binary values are JSON booleans; text strings are at most 255
characters. Timestamps are ISO 8601 with a timezone. Image values are Base64 JPEG:
the PC caps the Base64 string at 96 KiB and the integration accepts up to 128 KiB.
Both sides limit each edge to 512 pixels. The integration decodes each new cover
off the event loop. Bad image data or metadata clears the previous cover and
leaves other readings intact. Missing or duplicate IDs still reject the frame. The
only image reading is `win_media_album_art`, gated by the media-title privacy option
and never mirrored into `controls.values`. Unavailable values MUST be
null. Non-numeric readings have empty units/state classes. Additional UI metadata
such as `recommended` is permitted. Limits: 8 MiB/message and 10,000 readings.

HA creates numeric/text/timestamp sensor entities, binary_sensor entities and image
entities.
Per-reading availability is independent of HWiNFO health. An empty text value is
valid. Wrong types, invalid timestamps, NaN, duplicate IDs and identity changes
are rejected. Changing an established reading's kind/unit makes it unavailable
to avoid corrupting its history. Full snapshot payloads are complete replacements.
Unselected/missing readings become unavailable, never zero.

HWiNFO temperature readings can include the boolean `temperature_delta`. When
true, the reading measures a difference, such as the distance to TjMAX. For
example, a margin of 20 °C converts to 36 °F.

HWiNFO IDs remain three 8-digit hexadecimal components: sensor ID, instance and
reading ID. Windows IDs have win_ prefixes; volume and adapter identities use
hashes of Windows volume/interface GUIDs, never the drive letter. App diagnostics
use app_ prefixes. HA unique IDs additionally include the PC UUID. Volume IDs
survive unplugging, reinsertion and app restart; formatting a volume may give it
a new identity. Catalog metadata is retained locally without sampled values.

No deltas: reconnect receives a full snapshot. HA detects silent servers after
max(30, 3 × publish_seconds + 10) seconds and reconnects with exponential backoff
up to 60 seconds plus jitter. HWiNFO freshness uses its poll timestamp; unchanged
values are not stale. Windows freshness uses monotonic completion age, allowing
at least 30 seconds or three collection intervals.

mDNS `_what._tcp.local.` advertises id, version=2, tls=1. Discovery is only a
hint: it never conveys credentials or silently changes a paired address/pin.
Use manual pairing or reconfiguration where multicast/DHCP changes require it.

Service Stop and port changes close existing clients. Start/Restart keep identity and credentials. Reconfigure the paired HA port after changing it.


## Power-mode identifiers

`controls.power.mode_keys` optionally reports `ac` and `dc` using `efficiency`,
`balanced` or `performance`. New integrations send these keys in `power_mode_ac`
and `power_mode_dc` commands. Apps also accept the original English labels and
continue publishing `controls.power.modes` for older integrations. Entity IDs and
the labels shown in Home Assistant are unchanged.

## Optional ui_feedback_v1 extension

HA advertises `ui_feedback_v1: true` in auth; WHAT confirms it in hello. Only
negotiated peers receive `ui_probe` frames. Each has a random 32-character hex
`id` and a `keys` array containing at most 16 source identifiers (512 characters
each). An empty array is a connection check. WHAT sends a probe every five
seconds and keeps at most one outstanding probe per peer. If a telemetry write
is still pending, the due probe sends when it drains instead of waiting for the
next five-second tick. This check is separate from sensor publishing rates.

HA replies with `type: "ui_feedback"`, the same `id`, and an `entities` array of
at most 32 full entity IDs. Lookup uses the paired PC's unique ID and config
entry; it reads current HA registry names and cannot change entities or run
commands. Changing the expanded sensor invalidates the previous lookup. Late
or replayed replies do not update the displayed communication time.

The same frames travel over authenticated API and signed MQTT sessions. UI
frames never extend HA's telemetry freshness deadline. Peers without this
extension continue using the existing stream and command protocol.

## Optional delta_v1 extension

Clients request delta streaming with `"delta_v1": true` in auth. The server confirms it in hello.
Without confirmation, the client accepts the original full-snapshot format;
without an auth request, the server sends the original format. Protocol stays 2.

For negotiated streams the first snapshot has `sequence: 1`. Every subsequent
frame increments sequence by one. A delta has `type: "delta"`, `sequence`,
`base_sequence` equal to the preceding sequence, `sensors` containing only changed
or newly selected rows, and `removed` containing IDs no longer shared. Other
envelope fields retain their snapshot meanings; `publish_seconds` is the heartbeat.
A heartbeat can be a delta with empty sensors/removed arrays.

Clients may also offer `"metadata_delta_v1": true` in auth. Once hello confirms both
capabilities, a delta can omit unchanged `selected_sensor_ids` and `voicemeeter`.
An included field replaces its previous value, including an empty selection. A
full snapshot clears any previously shared fields it omits. Each authenticated
connection keeps its own baseline, including MQTT sessions.

Local discovery is independent of the wire budget. The sender admits up to
10,000 selected readings per peer in stable catalogue order after applying
module and local/cloud permissions. If more readings qualify, later readings
can take a slot when an earlier reading is deselected. When the saved selection
exceeds 10,000 IDs WHAT omits both `selected_sensor_ids` and `entity_cleanup`.
It sends the complete selection again as soon as it fits. A partial list must
never be used to decide which entities to remove.

Clients can independently offer `"flux_delta_v1": true` with `delta_v1`.
Once hello confirms both flags, an omitted `flux` field on a delta retains the
previous f.lux controls. A permission or availability change sends a replacement
object. Turning Extended Controls off sends a full snapshot without `flux`,
which clears the grant. Clients without this capability receive the current
object on every emitted frame while Extended Controls are on.

HA validates each frame before applying it. Missing baselines, gaps, malformed
rows, invalid removals and an accumulated catalog above 10,000 readings cause a
disconnect and a fresh authenticated connection/full snapshot. Reconnect does not
erase entity identity/history. Each client has its own last-sent baseline, so
skipping telemetry while a slow socket drains cannot corrupt its next delta.

Telemetry uses a non-restarting 50 ms batching timer. Native events bypass that
timer and have a maximum of 32 snapshots queued per client. A client exceeding
that bound is disconnected for resynchronisation; this is a state stream, not a
durable event journal. The producer-to-network event queue is also bounded. No
delivery guarantees apply across disconnects, suspension or app shutdown.
There is at most one outstanding WebSocket frame per client. A blocked client
is disconnected after 30 seconds. Frame count/bytes/delta count are logged about
once per minute while clients are receiving data; no sensor values are logged.

## Optional display configuration

Protocol 2 snapshots/deltas may carry a `displays` object: boolean `enabled`, `available`, `control_enabled`, `busy`, `pending`; string `status`, `active_layout`; `monitors` (at most 32) and `layouts` (at most 32). Monitor IDs are 24-character lowercase hex hashes of device paths. Monitor rows contain name, connected/enabled/primary booleans, group ID, mode (`extended`, `mirrored`, `disconnected`), integer x/y/width/height/rotation, and numeric refresh in Hz. Layout options contain UUID id, name and available. The server keeps full saved layouts private.

Command action `display`, args `operation` plus relevant strings: `extend`, `disconnect`, `primary` take `monitor`; `mirror` takes `monitor` and `source`; `restore` takes `layout_id`; `keep` and `revert` need no additional fields. Named save/delete are local GUI only. Remote layout commands require the Displays submodule and the layout permission, checked before execution with the authenticated session lease. No shell expansion or arbitrary native configuration payloads are accepted. A verified layout takes effect immediately. If verification fails, recovery data remains available for Keep or Revert. Check subsequent metadata for the current state.

### Monitor controls

The optional `displays.ddc_enabled`, `ddc_control_enabled` and `ddc_busy`
flags describe hardware control. A permitted monitor can include a `ddc`
object with `brightness` and/or `contrast` as whole percentages. If present,
`input` is the current integer code and `inputs` contains 2–32 unique choices
with a numeric `value` (1–255) and a printable `label`. Unsupported fields are
omitted. Read-only homes and cloud routes without explicit control access do
not receive the hardware control values. Individual sensor publishing rules
apply separately.

Use action `display` with exactly four arguments, as in
`{"operation":"ddc","monitor":"0123456789abcdef01234567","feature":"brightness","value":25}`.
The feature must be `brightness`, `contrast` or `input`. Levels use integers
0–100. An input code must be advertised for that monitor. The app validates
the session, permission, target and deadline before writing. Level changes
require hardware readback. A successful input response acknowledges the
request because the old connection may immediately disappear.

## Voicemeeter

Selected mixer readings, including signal levels in dBFS, use the normal sensor
stream. When the PC permits mixer control for a connection, the `voicemeeter`
snapshot also includes the available strips and buses. Each channel has an ID,
a name, gain in dB, mute state and an optional list of supported controls.
The installed mixer edition determines which controls appear.

Direct and MQTT connections use the same `voicemeeter` command. Supply the
channel ID, a parameter (`gain`, `mute`, or an advertised control ID), and its
typed value. For example, `{"channel":"strip_0","parameter":"solo","value":true}`
enables solo on a strip that supports it. A subsequent snapshot or delta reports
the mixer state. Raw SDK parameters, scripts, MIDI, device selection and audio
callbacks are available through Mixer tools on the PC.

## Windows notifications

Optional `controls.notifications_enabled` boolean advertises the separate PC-side permission without changing the existing permissions object. Command `notify` accepts string `title` (1 to 63 UTF-16 units, one line), `message` (1 to 255 units), and optional `level` (`information`, `warning`, `error`). Reject unknown fields, NULs and whitespace-only content. Authenticated session and Windows-module permission are checked immediately before submission on the GUI thread. One request/second maximum; no queued retries. Success acknowledges submission to the local tray notification API, not visible delivery.

## Keyboard/mouse commands

Optional controls.input_enabled is a boolean (absent means unsupported/disabled). The existing permissions object retains its original keys. Command action keyboard accepts exactly one of keys (1-6 supported unique key names) or text (1-1024 UTF-16 units). Command action mouse accepts integer physical desktop x/y, optional button (none/left/right/middle), and optional clicks (1/2, only with a button). Both require the independent input permission. Standard command replies and session cancellation apply; never retry automatically.

## Windows media transport commands

Media transport actions share the `media` permission with the audio actions. Commands `play`, `pause`, `stop`, `next` and `previous` require an empty args object. `seek` takes `value` in seconds (0 to 604800), `shuffle` takes a boolean `value`, and `repeat` takes `value` `off`, `one` or `all`. Unknown fields, wrong types and out-of-range values are rejected before dispatch.

WinRT exposes the write side only through a session manager, which is not safe to await on the UI thread, so the app runs each transport action through `helpers/WHAT.WindowsHelper.exe --guarded-media-command <action> [value]`. The helper acquires the current GlobalSystemMediaTransportControls session, writes one `R` byte to standard output, and only then does the app check the session lease, permission epoch and dispatch deadline; approval is a single `Y` byte. Without approval the helper exits without side effects. A missing or stale session fails with "The current media app did not provide a session". Only one Windows command runs at a time, so a second transport action is rejected rather than queued. Success means the WinRT call returned true, not that playback visibly changed: individual apps decide whether to honour a request even when the matching `win_media_can_*` reading is true (seek in particular), and the next snapshot or delta carries the resulting state, position and capability readings. Transport commands are never retried automatically.

Home Assistant uses the current session's eight boolean `win_media_can_*` flags in `controls.values` to decide which playback buttons to show. The supported suffixes are `play`, `pause`, `stop`, `next`, `previous`, `seek`, `shuffle` and `repeat`. A missing or false flag hides that feature.

Media control values require both the PC's media permission and the installation's control permission. A reading with no saved route can supply the player on Local without a separate sensor entity. Each saved route applies to both the sensor and its control copy, including the eight flags. Off withholds both copies. Removing a flag does not revoke command permission. Album art is never included in `controls.values`.


## Connection Choices

Snapshots include `connection_options` with boolean `remote_enabled` and
`mqtt_enabled` fields. HA applies new permissions only over the certificate-pinned
direct connection. Remote and MQTT sessions can revoke existing permissions but
cannot enable another route. This metadata contains no URLs, broker credentials
or pairing secrets. An unchanged choice does not reload the integration.

## Parent App State and Commands

Snapshots include an optional `app` object with `version: 1`. Its booleans are
`control_enabled`, `logging` and `restart_available`. `publishing_interval_ms`
is an integer from 100 to 60000; `high_interval_ms` is from 50 to that normal
interval. `uptime_seconds`, `cpu_percent` and `memory_bytes` describe WHAT.exe.
CPU is normalized across logical processors. Memory is the working set. CPU and
memory can be null before the first successful sample. Samples run every five seconds.

`app.update` contains `installed`, nullable `latest`, nullable `release_url`,
nullable UTC `checked_at`, `channel` (`stable` or `beta`) and `busy`. The latest
checked release is independent of the release selected for installation. Failed
checks keep the previous result and timestamp; changing channel clears them.
Credentials, authentication source and download URLs are never included.

The existing authenticated command envelope accepts `app_logging` with a boolean
`args.value`, `app_publish_interval` with an integer `args.value`, and `app_restart`
with empty arguments. They require `controls/what`, enabled locally in Pairing and
Security. This permission is independent of Windows module and power controls.
Publishing intervals below the current high-priority interval are rejected.
Settings replies mean applied in memory; normal asynchronous YAML persistence follows.

Restart launches the same executable and profile. The replacement waits up to
30 seconds for the previous process to exit before acquiring the profile lock.
The old instance acknowledges before quitting, rechecking connection and permission
before shutdown. HA never retries a command automatically. Test mode accepts restart
without actually restarting. Installation and update downloads remain local actions.

## Multiple Installations

The Windows configuration assigns each installation a stable local ID, name,
transport, enable switch and separate pairing token. Pairing credentials are
never included in telemetry. The PC device ID remains unchanged. Protocol version
stays 2.

Incoming TLS authentication selects the installation by token. Outbound API and
MQTT sessions belong to that installation. Each owns retry timers, command leases,
sequence numbers and delivery baselines on the existing network thread. Changing
identity or permissions, or deleting an installation, revokes its queued command
leases before the worker processes the change. Renaming and editing connection
settings keep the existing route alive during handover. Global policy revocations
still invalidate every affected stream.

`connection_options` describes only the receiving installation. UI entity
lookups retain their installation name. WHAT sends `entity_cleanup` only to
the chosen installation over local sharing. Requests carry a unique `id`,
`review_version: 2`, an operation, a zero-based `page` and a `disabled_only`
boolean. The default review excludes disabled entities.

- `preview` freezes eligible IDs and registry identities for 120 seconds.
- `page` uses the preview token and authenticated session. Both operations
  return status `preview` with the request ID, token, review version, scope,
  page number, total count and up to 100 IDs. Verified pages reset the idle timer.
- `remove` uses the same token, session and scope. The Windows dialog expires
  after 110 seconds of inactivity. Home Assistant rechecks eligibility, registry identity,
  PC key and enabled state. Replacing the preview or disconnecting invalidates
  approval. Older peers cannot approve a truncated preview.

Capacity warnings track each connection separately. A home stays at capacity
while any active connection has a fresh report at or above its limit.

Remote-only onboarding stores explicitly supplied pairing credentials and enables
the selected receiver. It creates no trusted readings until a full authenticated
hello and validated snapshot arrive. MQTT HMAC checks use that installation's token,
including when several installations share a broker and PC topic namespace.

Snapshots and deltas can include a `connections` array describing all named
installations. The network worker attaches the current report to every outgoing
reading or event frame. Each row contains only:

| Field | Meaning |
| --- | --- |
| `id` | Stable installation ID, 32 lowercase hexadecimal characters |
| `name` | User-supplied name, 1 to 80 characters |
| `type` | `api` or `mqtt` |
| `status` | `connected`, `disabled`, `stopped`, `waiting`, `connecting`, `retrying` or `error` |
| `scope` | `none`, `local`, `cloud` or `hybrid` |
| `connected_since` | UTC Unix milliseconds, or 0 while disconnected |
| `last_reply` | UTC Unix milliseconds, or 0 before the first confirmed reply |

The array has unique IDs and uses the existing 10,000-entry protocol safety limit.
Unknown row fields, invalid values and duplicate IDs reject the frame. Older peers
can omit the array. There are no addresses, usernames, credentials or raw error
messages in this report.

The integration creates one diagnostic status sensor per installation under the
PC device. Renaming keeps its entity ID. Removed installations become unavailable;
cleanup leaves diagnostic registrations and history intact. All reported states
become unavailable when the receiving Home Assistant loses contact with WHAT.

### Coordinated Transport Changes

Peers negotiate `transport_switch_v1` during authentication. Each installation
keeps its API and MQTT configurations with one selected transport. Its frames
include `connection_config`: a fresh 32-character hex `revision`, `preferred`
(`api` or `mqtt`), boolean `remote_enabled` and `mqtt_enabled`, and the PC's
`direct_host`, `direct_port` and SHA-256 `fingerprint`. This profile describes only
the receiving installation. It contains no token or broker credentials.

The integration applies this PC-authenticated configuration without reloading its
entry. A manually changed pairing or credential still triggers the normal reload.
For an initial MQTT-only pairing, the profile supplies the direct endpoint and
certificate pin; an existing manually configured direct address stays unchanged.

A replacement receives one snapshot for validation and cannot issue commands or
receive the ongoing stream yet. After draining outstanding command replies, Home
Assistant sends `transport_activate` with a fresh 32-character hex `id` and the
profile `revision`. WHAT checks that the candidate matches the current selection,
revokes the old peers and their command leases, and replies with a `command_result`.
Home Assistant then adopts the candidate and saves the verified startup route.
It continues reading the current stream until activation succeeds. Failed offers
preserve completed updates and the existing receive deadline. Commands are never replayed.

With no authenticated peer on the current transport, WHAT applies the selected
transport immediately. Initial pairing has no handover deadline.

During a live handover, failed validation or a changed revision leaves the current stream active. After
30 seconds without activation, WHAT restores its previous transport selection and
reports the failure. Disabling or deleting the installation cancels the handover.
Older peers can keep their existing connection; automatic handover requires both
updated components.

## Leaving launched applications running

Saved commands have a **Leave Launched Apps Running** option in WHAT's command
editor. The `what.run_command` action accepts `leave_running: true` for inline
PowerShell, PowerShell 7 and CMD commands. It is off by default and is not supported
for WSL or custom sensors. Set the option in WHAT for named commands; Home Assistant
cannot override their saved definitions.

The shell must exit successfully within its timeout. Only then may its child
applications remain running. Failure, cancellation, permission revocation before
completion and timeout still terminate the command and its children. After a
successful release, WHAT stops collecting output and cannot cancel those apps.

For example, `Start-Process notepad` with `leave_running: true` keeps the launched
application open after PowerShell exits. A command that never finishes still times out.
