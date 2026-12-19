# UI missions: history

What was found, and why the code is the way it is. The modules: `players/missions/ui_missions.h` and its Lua surface
`players/missions/ui_missions/ui_missions_lua.h`; the families' Lua half is `tools/dev/native_gate_ui_replay_core.lua`. Newest last.

## 1 Nov 2026: slot 1's missions and conversations replayed

The decision (reports/LOCKSTEP-UI-MISSIONS-20261101.txt, model (a) of its decision section): slot 1's missions and
conversations are replayed on every client; slots 2+ are refused until MD has a player per slot (model (c)). In that
first form the families were off by default, and the guard refused the calls of slots 2+ because MD acts on
`player.entity`, which is slot 1's. Missions per player (`mission_owners.h`) later let slots 2+ capture and apply the
missions family inside their own scope. Conversations stay one manager per process; conversation owners
(`presentation/ui/replay/conversation_owner.h`, `native_gate_conversation_slots`) let other slots start and answer their
own. Both families are now on by default.

## The missions family (op 0x48)

AbortMission, SetActiveMission, MissionBriefingInteractButtonClicked, StartBriefing and StopBriefing are FFI exports the
UI guard hooks (group missions). Each reaches MD at once on the mission's or offer's cue, or sets the mission
manager's active mission (pinned 9.00):

| Export | 9.00 RVA | What it reaches |
|---|---|---|
| AbortMission | 0x175860 | Cue_RaiseCueEvent 0x63b event_mission_aborted |
| StartBriefing | 0x1bbcb0 | 0x63e event_briefing_started (0x11228d0), or 0x641 submission selected |
| StopBriefing | 0x1bc9e0 | 0x63f (0x1122990), or 0x642 |
| MissionBriefingInteractButtonClicked | 0x1b49c0 | 0x640 interact button |
| SetActiveMission | 0x1b7010 | 0x113b760 / 0x113b920 on the manager |

On the clicking client the guard's hook captures the call (which export, the cue as a reference, the briefing's
texture and flag) instead of refusing it, and answers what the menu expects (SetActiveMission: true; the menus do not
read it). Every client calls the export at capture + delay from the probe's frame, in call order with the other
Lua-run events (the replay's bypass: the guard lets it pass). A call of slot k runs inside slot k's call scope of
missions per player, so MD's player is slot k's in what it reaches.

## The conversation family (op 0x49)

StartConversationFromMenu, StartSubConversationFromMenu, ProceedFromMenu, ReturnFromMenu, CancelConversation,
UnsuspendConversation, SelectDialogOption and SelectBackOption are Lua C globals the Lua core wraps by name (the
global's number, then the core's value codec). The four without component arguments are also captured here when a
script reaches the C function past the wrapper (the core UI's dialog menu, or a function value held from before the
arming). SelectDialogOption carries one number, the button, in the core codec's form: count 1, the number tag, the
double's bytes. Applied in the probe's frame through the stock function on every client.

The conversation manager is one per process, updated in U::UniverseFrameUpdate (0x9fdef0 -> ConversationManager::Move
0x1177d60) at game time. StartConversationFromMenu queues a request (+0x1c0) only while the manager is idle (+0x1a0 ==
1, set by X4::GameClient::Init).

Later additions to the family's wire numbers:
- Hiring (16): the Lua core's hire scope around MapMenu.buttonHire (K.HIRE_MONEY). The NPC's fee,
  TransferPlayerMoneyTo the NPC's station, is an event of this family in call order with ProceedFromMenu('g_hire',
  ...). It is a wire number of the op only: no guard entry is claimed for it, because the trade family holds that
  export.
- The answer to a fleet ship's question (17): RaisePlayerInteractionEvent, carried as the notification's sequence
  (`mdv_interaction_seq`, presentation/ui/menus/md_media.h), because an interaction ID is a client's own. The answer
  starts the conversation that follows it. Without conversation owners only player 1 may answer, since that
  conversation is MD's player's. With them any slot gives it, as a start: its apply takes the conversation for its
  slot first (K.ANSWER).
- A mission offer's interaction (19, 18 Dec): the target monitor's click on an offer raises a 'missionoffer
  interaction' (CreateInteractionDescriptor2 with the offer's Lua ID; md.Conversations accepts its param2 with
  accept_offer, and the offer's script opens its conversation and briefing). That ID names no notification, so the
  answer's capture refused it (not_a_question) and the click did nothing for every player. Now an interaction ID
  that is no question is read through X4's handle table (`mdv_offer_interaction`): its first value the text
  'missionoffer interaction', its second a cue value; that cue travels as a reference (1 + 12 bytes), and every
  client raises its own 'missionoffer interaction' for it at the apply (K.OFFER), as the clicking slot: the offer
  claimed for it, the conversation taken for it, in its scope. Any other ID stays refused: a notification's
  question has its own number (17), and the other interactions the UI raises (encyclopedia entries and the like)
  carry no cue. Switch native_gate_offer_monitor (default on; off with Linux players); status `offer_talks=`.

The capture's slot rule, as it stands: slots 2+ are refused, except the missions calls of missions per player and a
conversation's calls of its owner. With conversation owners armed, slot 1 too answers only what it may.

## Cue references

A mission or offer ID is an MD cue's ID in the universe ID map: AbortMission and StartBriefing look it up with
0xced70(map, id, 0) and cast to MD::Cue (vtable 0x2c75170 at offset 0). It travels as the ID and a 32-bit check of
the ID and the cue's script module name (cue +0x160 definition, +0x150 module, +0x18 name). A module that cannot be
read gives no reference, never a guessed check. An ID naming no cue on a client is gone there, the same everywhere
when the worlds agree; a check that differs stops (ui_ref_mismatch, stop 164). The Lua core uses the same reference
for SignalObject's offer argument.

## The managers and the pins

X4::GameClient's mission manager is the pointer at 0x6cf1658 (0x3d0 bytes, constructor 0x1137710). Its offers are a
vector at +0x48..+0x50 of 0x350-byte entries, its missions a vector at +0x60..+0x68 of 0x5d0-byte entries, each with
its ID at +0. The conversation manager is the pointer at 0x38ee230: state at +0x1a0, current conversation at +0x80.

The pins, checked at the arming (9.00), are the code that gives these offsets and events their meaning:

| Pin | 9.00 RVA | What it shows |
|---|---|---|
| AbortMission | 0x175860 | the missions vector +0x60 of 0x5d0, Find(map, id, 0), event 0x63b |
| SetActiveMission | 0x1b7010 | |
| MissionBriefingInteractButtonClicked | 0x1b49c0 | event 0x640 |
| StartBriefing | 0x1bbcb0 | the offers vector +0x48 of 0x350, event 0x641 |
| StopBriefing | 0x1bc9e0 | event 0x642 |
| StartConversationFromMenu | 0x276b01 | queues only while idle: +0x1a0 == 1 |
| the conversation state writer | 0x11784a2 | +0x80 and +0x1a0 |
| the mission manager's creation | 0x12334b0 | stores 0x6cf1658 |
| GameClient::Init | 0x1224bd1 | stores 0x38ee230 |

## The receipt

`|UIMIS_1:` holds, with missions, the manager's offer count and, with conversation, the conversation manager's state
and whether it holds a conversation: a capture or an apply that took on one client only differs there. Mission count
and active mission are rows only (UI_MISSIONS_STATE): the guidance_local feature's own guidance is a mission on one
client by design (reports/LOCKSTEP-UI-REPLAY-20261030.txt, item 14).

## Fail closed

Nothing runs without the families. The arming claims the entries in the guard (dispatch by entry,
docs/LOCKSTEP-REGISTRY.txt section 3); the guard's hook then asks this module first, and it answers "not ours" (refuse
as before) for every call it does not capture. At the replay's first pass the guard must be armed with the families'
groups, so calls of other slots and calls the Lua core does not see are refused.
