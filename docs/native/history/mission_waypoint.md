# Mission waypoint: history

What was found, and why the code is the way it is. The module: `players/missions/mission_waypoint.h`, armed with
missions per player (`mission_owners.h`). Newest last.

## 3 Dec 2026: a split at an autopilot gate approach

In a live factions game (0.25.1) player 1 flew on autopilot into player 2's sector (tick 5280). At tick 5313 client 2
alone ran move.autopilot's navigator handler: `event_object_changed_attention` of a gate of `$gates` turning inzone,
with the condition `event.object == player.activemissionwaypoint`. Its NPCUseCase_NavApproachJumpGate signalled
`player.entity` 'npc_usecase', the use-case manager made its instance and found its actors, and client 2 took four
shared runtime IDs that client 1 did not. The rows showed it: SCRIPT_RNG counted two more executions, two more range
draws and one more raise; MPP_NOTICE had the frames of the nine listeners of the signal; the caller rows had
FindUseCaseActors. The world stayed equal (census at 5400), but every step digest from 5314 carried the runtime-ID word.

## Why only client 2 (9.00)

`player.activemissionwaypoint` is the player case of Scripts::EvaluateKeywordProperty (0xcd5910); its call at
0xcd7f85 asks 0x5ea3c0(mission manager) for the active mission's guidance record. The pinned bytes from 0xcd7f7e are
the manager's load, that call, the null test, and the call of the record reader 0xb61d90.

| Fact | Value |
|---|---|
| missions vector in the manager | +0x60 |
| one mission entry | 0x5d0 bytes; the active index at +0x80 |
| guidance record in the entry | +0x420, valid when its first word is set |
| waypoint ID in the record | +0x120 (read by 0xb61d90) |
| ID lookup | 0x153100; null for 0 or a gone object |

The record is written by the manager's guidance update 0x113cbd0(manager, ...): a copy of the entry's targets (+0x2c0,
copy 0x1143850), the route from X4's player to them (0x11461c0, which clears and sets +0x118/+0x120, writing the ID at
0x11493d6 from the component's +8; its galaxy route search 0xa32f80), the result kept in +0x420, the copy freed
(0x114acb0). The update keeps its copy in a 0x1a0-byte stack frame; our record has 0x400 bytes, room to spare. X4 runs
the update for whatever its active mission is at that moment: the manager's guidance timer (0x113fb10, timer at
manager +0x30, 150 ticks), its event listeners (0x113fae0 in eight vtables), SetActiveMission (0x113b920) and more.

Between frames X4's active mission is a client's display (`mission_owners.h`, the 'active' header): on client 1 player
1's own plotted course, on every other client slot 1's simulation mission. So slot 1's mission record was refreshed on
client 2 and stale on client 1, and inside the autopilot's frame (where X4's active mission is slot 1's on both) the
property read a different gate on each client.

## The rule

Inside a script frame (a keyed script scope of `script_rng` on the frame thread, outside a presentation scope)
`player.activemissionwaypoint` answers from the simulation for the frame's player: slot k inside slot k's scope, else
slot 1. The answer is the waypoint of that player's simulation active mission (`mpp_active[k]`; slot 1's once learnt),
from that player's position. Before a slot's first refresh (in a session of one player: never) X4's own record
answers. The gate computes the waypoint with X4's own update steps into a record of its own, once every 30 ticks at a
fixed phase (7) and whenever the slot's active mission changed, in the slots' pass (frame thread; every slot outside a
scope, slot k inside its own scope where X4's player is player k). The answer is a record of the reader's shape: the
first word set, the ID at +0x120. Everything else asks X4's record as before, so the HUD and the map show this client's
own course. The route searches take the guidance route's local IDs (`guidance_local`, rule 'route').

The patch: a page within a 32-bit call's reach of the site holds `mov rax, amw_record; jmp rax`, and the call at
0xcd7f85 is rewritten to call the page, by compare-and-swap (`view_cas_bytes`).

Pinned: the property's call, the record reader, the update's layout, and the heads of the copy, the route and the free.
Otherwise the module stays off and the status says why. No Linux twin: mixed Windows/Linux games set it off.
