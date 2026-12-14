# View events: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/attention/view_events.h`
(before the move `lockstep_view_events.h`). Newest last.

## 2026-11-30: one client's view key raised MD events

Seen with the signal rows of a two-client run: client 2 alone had MD event frames one tick after each of its local view
keys (external view, cockpit view), raised with no script frame above them. The stack: X4::GameClient::vfunc2
(`0x122d2ac` / `0x122cfb1`, the client's input) -> U::UniverseMapBehavior's view switch (`0x9fa8e4` / `0x9fa36d`) ->
EventSource::PostEvent `0x99a3f0` -> the dispatch at once (`0x99a4ed`, `0x99c5b0`) -> the cues.

What X4 does (read and pinned in 9.00): each view switch of U::UniverseMapBehavior posts a view event on the player at
the game time, then calls `0x9fbd40`, which signals player.entity 'deactivate_cinematic_camera':

| view | call site | event | vtable |
|---|---|---|---|
| cockpit | `0x9fa361` (in `0x9f9fe0`) | U::CockpitViewActivatedEvent | `0x2baf538` |
| external | `0x9fa8d8` (in `0x9fa3f0`) | U::ExternalViewActivatedEvent | `0x2baf420` |
| external target | `0x9fafc1` (in `0x9faad0`) | U::ExternalTargetViewActivatedEvent | `0x2baf3e8` |
| floating | `0x9fb636` (in `0x9fb120`) | U::FloatingViewActivatedEvent | `0x2baf490` |

MD hears these as event_player_activated_cockpit_view / _external_view / _external_target_view / _floating_view, and
only md/scenario_tutorials.xml listens (no tutorial is offered in a session). They are one client's view: raised on one
client only, they are MD evaluation on one client.

The cinematic-camera signals (`0x9fbd40` and the live stream's four) are not touched here: they hold MD state while a
cinematic camera runs (md/cinematiccamera.xml) and became per-player actions separately.

The fix: the four PostEvent calls point at the gate's wrapper (a stub on the pilot slots' near page at `+0xfc0`, after
the door trampoline at `0xfa0` + 19 bytes). While the module is on, an event of one of the four vtables is released the
way PostEvent releases a dispatched event (its vtable slot 0, the deleting destructor `0xf04b0`, with flag 1) and is not
posted. Any other event goes to X4's PostEvent unchanged. It is the same for every slot, player 1's view key too.

Pins, checked before arming: PostEvent whole (807 bytes); each call site's window from 0x70 bytes before the call to
0x10 bytes after its start; and each of the four vtables' slot 0 is the destructor. Arming is refused once ticks were
issued. When X4's calls cannot be put back at the stop, the sites stay ours and the wrapper passes every event through.

## 2026-12-02: one gate for both X4 builds

The pins are mapped to the hotfix build through the build table like every other pin.
