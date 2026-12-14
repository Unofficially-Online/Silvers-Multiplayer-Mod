# World action trace: history

Why chosen scripts' load-time actions were traced, and how an action is identified without trusting it. The
modules: `src/native/engine/diagnostics/world_trace/world_action.h`, its pins `world_action_pins.h`
(`world_action_pins.md`) and its Lua surface `diagnostics/world_trace/lua/world_action_lua.h`. Newest last.

## Pre-admission actions (27 Oct 2026)

While the session's save loads (boot phase 2, before the first step), AI scripts already run actions, and their
random draws used the thread's RNG word, which differs per client. To find which actions draw, the trace observes
every nested script action through the nested action dispatch (`determinism/scripts/npc/nested_action.h`). An
action is selected when its owner is an AI script context (ExecState owner tag `0x66`; tag `0x5d`, an MD cue's, is
counted as another context) whose entity maps to a saved ID named in the manifest, and the script's name and version
match. Up to eight scripts of at most two owners.

The owner check has numbered reasons for an owner it cannot place: 1 the guard read failed, 2 the tag or context,
3 the context type, 4 the entity, 5 the runtime ID, 6 no saved ID, 7 a known owner whose script name cannot be read.
A known other context (an MD cue) is its own status, so an unresolved owner never silently counts as foreign. The
world values trace hands these to the unknown owner capture (`world_unknown.md`).

For a selected action the record keeps the RNG word, program counter and flags before and after, the guard read
before and after (node, exec state, frame `= exec + 0x38`, context, entity, script, program, the node's class and
Execute, its chance field), and the phase sample (game, real and saved time, the loading flags: app state `0x26`
with the loading flag, or `0x20` without). The guard reads the node at the slot the program counter selected on
entry; the counter itself may jump during the action. The program's hash folds the classes of all its nodes, so a
different program cannot pass as the same one. GetSafePos, CreatePosition and SetValue actions are told apart by
their vtable and Execute (stages 1..3); any other class is stage 0 and only counted when its RNG word moved
(`unknown_rng`).

The trace calls no X4 getter, writes nothing in X4 and corrects no draw. The original runs exactly once, on every
path, also when the trace refuses or fails. Nested actions are linked to their parent record; an unobserved nested
action is counted on the parent. At the stop the callback stays installed: dispatch calls still in flight on other
threads go on calling the original.

## Rows (27 Oct 2026)

Each action is exported as three rows. Part 0 is the action: who ran it (saved ID, script name and version, slot in
the program), the hash of the program's node classes, the class of the action node and its Execute, the chance
field, and the thread's RNG word before and after the action, with the program counter and flags. Parts 1 and 2 are
the guard read before and after: the raw node, exec state, context, entity, script and program addresses, and a
copy of X4's phase sample (game, real and saved time, the loading flags). Raw addresses are local evidence of one
run; they are never compared across clients. `tools/dev/native_world_action.py` reads the rows.

## What the trace does not cover

Evaluated coordinate Values and chance draws made before the dispatch are outside the bracket, and so is clean-up
after an exception. The status row states `value_coverage=0 chance_coverage=0 exception_cleanup=0` on every run.
The values came next (world_values, 28 Oct).

## Boot bound (4 Dec 2026)

The phase check's limit on the time since the boot started follows the boot's own limit (`boot_limit_ms`) instead
of a fixed 120 s, after busy saves needed a longer load.
Removed in cut group 4 (8 Dec 2026): the load-time world trace chain, dead in play.
