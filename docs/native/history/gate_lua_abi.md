# Gate Lua ABI: history

The module: `src/native/engine/core/gate_lua_abi.h` (was `lockstep_gate_lua_abi.h`).

## Why a Lua module and not ffi
X4 deliberately removes `ffi.load`. The gate therefore loads as a Lua 5.1 C module, the same ABI the older fixed-tick
module used, and resolves the Lua C API from X4's own loaded runtime.

## Optional functions
`lua_rawseti` is optional: protocol 3 needs it for the s.inputs list. `lua_touserdata` is optional: the media module
reads the cutscene descriptor the UI's StartCutscene is given (Windows gate; the Linux gate has no reader).

## Remote relay
`gate.relay_host` is set only before the gate starts. Once started only the same address returns 1, because the
probe repeats its configuration after the snapshot load reloads the UI (like gate.wire and gate.lookahead).
