# core: the gate

`gate.c` is the one translation unit of the gate DLL: it includes every module header in a fixed order, installs the
modules and runs the step admission. Beside it: the step and tick rate (`tick.h`, `tick_rate.h`), seeds, CPU homes,
timer resolution, the scope flags, the Lua ABI and exports (`gate_lua_*.h`, `gate_exports.h`) and the gate's common
helpers.

`net/` holds the network: peers, the relay wire and its crypto, NAT traversal, lookahead and the adaptive step rate.

The script-facing functions (`gate.*`) of a folder's modules are in that folder's `lua/`, one `<module>_lua.h`
each (a module split into parts keeps it in its parts folder); `gate.c` includes each file where its functions
stood in the unit.

Build: `python tools/dev/build_native_gate.py --zig <zig 0.15.2> [--test]`. Tests: `tests/` (the gate's test
program is `tests/test_gate.c`, which includes `core/gate.c`).
