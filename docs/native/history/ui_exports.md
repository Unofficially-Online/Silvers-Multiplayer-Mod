# UI exports: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/ui/replay/ui_exports.h`. Newest last.
See also docs/PLAYERS.md ("UI write census") and docs/ARCHITECTURE.md ("Generic FFI relay").

## How X4's UI reaches the game (early Nov)

X4's Lua UI reaches the engine through LuaJIT FFI: `ffi.C.Name` resolves through GetProcAddress, which reads X4.exe's
export address table (2378 named exports in 9.00). Engine code calls those functions directly, not through the
table, so redirecting a table entry catches the UI's calls only. After a savegame load X4 builds a new UI Lua state,
whose FFI symbols resolve again, so the module arms before the snapshot load.

At arming every export whose name does not read as a query (Get, Is, Has, Can, ... ; 802 exports remain in 9.00) and
whose address lies in an executable section (no data exports) gets its table entry redirected to a 16-byte stub
(`mov eax, index; jmp common`) on a page within 4 GB above the image, because the entries are 32-bit RVAs.
SetUserData is left alone: the userdata view owns it. The common handler saves the argument registers (rcx, rdx, r8,
r9, xmm0-3), calls ux_record(index), restores them and tail-jumps to the original function. No stub frame is on the
stack while X4's function runs, so its exceptions unwind as before (the handler has its own unwind entry).

## Observe: the census

A call counts when it happens in an admitted frame (boot phase 3) outside a relay bracket (gate.ui_exports_relay(1/0)
around the probe's own application of relayed commands): a UI write the other clients do not see. Per export: calls,
and rows (UI_EXPORT_ROW: tick, name, thread class) for the first few calls of each export, capped per tick. Calls
before the boot finishes count apart (boot=). The UI's own presentation calls (map, menus, camera) are among them: the
census is how the simulation writes get told apart from those.

A native check of 3 November (two clients, native_gate_ui_exports_test) is described in docs/PLAYERS.md.

## Block and relay

'block': an export marked with gate.ui_exports_block(name) that would be counted is refused: the handler returns 0 in
rax (the failure value of the bool, int and pointer setters) without calling it, counted as blocked=. Unmarked exports
are only counted.

Relay (with 'block'): an export given a kind string (gate.ui_exports_relay_kinds(name, kinds), one letter per argument
from its FFI declaration: U UniverseID, q 64-bit integer or other ID, i 32-bit integer, b bool, f float, d double,
s const char*) is refused the same way and its call is captured. The arguments are read from the stub's frame
(rcx/rdx/r8/r9 or xmm0-3 by position, then the stack). A UniverseID becomes its portable key (saved, or created with
native_gate_portable_created); a call naming an object without one is refused (unportable=). A string is copied (at
most 64 bytes). The record (u16 export index, the encoded arguments) is queued for the probe (gate.ui_exports_take),
which sends it through the input relay (input kind 0x58); every client, this one too, calls the export at the apply
tick inside the relay bracket (tools/dev/native_gate_ffi_relay.lua). The UI's write happens everywhere at one tick.

Fail closed: the export directory must lie inside the image, and every patched entry must still hold our stub's RVA
at each gate tick (stop reason 195). The entries are restored at the stop.

## Later

The per-family UI replay (ui_replay) and the UI guard (ui_guard) became the session's way of handling UI writes;
this module stayed as an opt-in beside the guard (tools/build_soak_overlay.py --ui-guard / --ui-relay).
