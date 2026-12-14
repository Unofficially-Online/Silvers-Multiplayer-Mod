# NPC action: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/npc/npc_action.h`.
Newest last.

## 2026-10-27: the NPC use-case lifecycle

NPC conversations and speech run from the NPC use-case MD scripts (NPC_UseCases), also outside fixture interrupts.
Every action of those cues gets a row: the nested action fields plus whether its cue was named and the cue's path. No
engine formatter, expression evaluator or variable getter is called to get the name. The speech action
(SpeakAction::Execute) marks its row as the owner of the speech request it makes. A nested foreign action never
inherits an ancestor's ownership, so speech started by another module is not credited to the NPC.

## 2026-10-29 and 2026-11-01: names from the cue's own fields

The names first came through the layout of X4's own name getter: its pinned code reads the cue's +0x160, +0x150 and
+0xc8 and walks the name map. They are now read with the guarded copy straight from the static cue's path fields
(`md/cue_name.h`), for every MD module. The getter's code, the name map walk and the two other ranges stay pinned as
the layout proof (`npc_layout_pinned`).

## 2026-10-30: a reader for the rows

A long play session stopped after about 518 s of game time: the rows filled at about 32 actions a second, 16384 rows,
and nothing emptied them without native_gate_npc_lifecycle. Rows are now kept only when something drains them
(native_gate_npc_lifecycle) or needs the speech ownership (native_gate_npc_diag). Play sessions keep none.

## 2026-12-02: both X4 builds

Pins map to the hotfix build through the build table.
