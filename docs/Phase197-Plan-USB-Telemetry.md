# Phase 197: USB telemetry

The owner, 2026-12-05: "USB telemetry should show. A good place would be on
this tab in the blank part. We have lots of USB connections. Camera, Mount,
AF, Mouse, Keyboard, and a 2 TB drive. When I plug in, the telemetry should
populate with what is plugged in, what it is plugged into, what is
controlling it, and I should know if it is creating noise so I can adjust
where things are plugged in."

## What it shows

Under CAMERA on the control panel: one advice line, then each USB device in
two lines (what it is, name, negotiated speed; controller, hubs and port,
and driver), the devices unplugged in the last 10 minutes, and the host
controllers by name. Updated once a second from a snapshot; rescanned within
a second of a plug or unplug.

## The honest limit

Software cannot see electrical noise. Windows keeps no counter for it, and
the host controller retries what it can silently. So 197 reports stand-ins,
each labelled as one, chosen because they are measurable and move with a
bad layout:

| Stand-in | Source | Severity |
|---|---|---|
| Camera and a drive on one root controller | CfgMgr32 parent chain | watch; act when drops line up with writes |
| Camera and a drive behind one hub | same | watch |
| USB3-capable camera running at USB2 | hub driver, `..._EX_V2` flags | act |
| Camera stream over a USB2 link | fps x frame bytes vs. typical link figures (estimate) | act |
| Stream near the USB % ceiling | same (estimate) | info |
| Dropped frames line up with disk-write bursts | 1 s samples over 120 s while recording | act with sharing |
| Drops at 0.5% or more in the last minute | camera's SDK count | watch |
| Frame errors or timeouts, 5+ a minute | capture thread stats | watch |
| Device drops off the bus 3+ times in 10 min | snapshot diffs | act |
| Windows problem code on a device | `CM_Get_DevNode_Status` | act |
| Hub port over-current, low power, bandwidth, failed enumeration | hub driver connection status | act |

## Records

`telemetry.db` schema version 3 adds `usb_device` (the full topology at
start, then each arrival or change) and `usb_event` (arrive, remove, change,
advice, scan_error). A version 2 database gains the two tables on open.
`[USB]` log lines carry the same. The emulator never writes the database.

## Stages

- **197.0** (3.3.170): all of the above. Not yet rig tested: CLEAR-NIGHT
  item 74.
- **197.1** (later, if wanted): the Dash panel, and a per-run summary row
  (the layout each recording was made on) joined to `drop_ledger` so the
  database can answer "do runs on a shared controller drop more?" across
  nights.
