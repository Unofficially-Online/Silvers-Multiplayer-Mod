# Radar events: history

What the radar-event hook is for and how it grew. The module:
`src/native/engine/determinism/scripts/radar/radar.h` (old `lockstep_radar.h`). Oldest first.

## The X4 mechanism

When a ship's radar (X4's Gravidar) finishes a scan, X4 posts `U::GravidarHasScannedEvent`. Every
`Scripts::ScriptEventHandler` listening gets it through its listener slot 224, `OnGravidarHasScanned` (9.00 RVA
`0xcb3da0`, 115 bytes; hotfix `0xcb3ec0`). For an AI script context (`AI::AIScriptContext`, vtable `0x2c6a270`) the
slot's entry is `0x2c6a970` (hotfix `0x2c69828`). The handler fills the context's current script-event record at
`this+0x18` with the keyword of `event_gravidar_has_scanned` and tail-calls slot 565, `HandleScriptEvent`. So an AI
script reacts to a radar scan inside this call, and whatever it creates there is made inside it.

The hook replaces the vtable entry with our handler by compare-and-swap. It never patches code, so restoring it is one
more compare-and-swap. The native handler still gets every call exactly once with its arguments unchanged.

## A read-only trace of the fixture's radar events (27 Oct 2026)

Added to see whether the fixture ships' AI scripts received the same radar events on every client. Each row holds the
tick, an ordinal, the registered ship whose script got the event, the registered ship the event came from (0 for any
other object), the third argument (unused by the 9.00 handler, so logged only as a diagnostic value) and the script's
name. The two-player validator compares the rows of both players.

The same day the ship table grew from 12 fixture actors to the full actor capacity, so dynamically enrolled ships are
found too. A pointer alone is not identity: a ship counts only when its runtime ID matches the one registered for it.

## Part of the creation registry (27 Oct 2026)

The hook began to feed the creation registry. It walks the event's source and its parents so the registry sees a
dynamically enrolled ship before X4 updates it, and it opens a creation origin scope of kind "radar" around X4's
handler. An object an AI script creates while it reacts to the scan then carries the radar as its origin and gets the
creation keys of that origin. From here on the hook was no longer only a trace.

## Exceptions inside X4's handler (28 Oct 2026)

A fault that unwound through X4's handler left the origin scope open. The call now runs in a `__try`/`__finally`:
on an abnormal exit the scope is aborted and the failure counted, which stops the session.

## Rows no longer stop a session (30 Oct 2026)

A full row table, an unreadable script name or an unreadable source ID used to count as a failure and stop the
session. They now lose a row and are counted apart (dropped, unreadable). Play mode (`native_gate_play_mode`) keeps
the counts and makes no rows. An event on another thread than the UI thread still stops the session: the serialized
radar pass and its keys depend on every event arriving on the UI thread.

## One gate for both X4 builds (2 Dec 2026)

The addresses go through the build table, so the same gate runs on 9.00 and on the hotfix of 2 Dec.
