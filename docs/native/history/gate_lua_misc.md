# Gate Lua misc: history

The module: `src/native/engine/core/gate_lua_misc.h` (was `lockstep_gate_lua_misc.h`).

## gate.sha256
The probe hashes its declared state every tick (about 16 KB). Pure-Lua SHA-256 cost about 4 ms per tick without the
JIT; the gate's BCrypt digest about 7 us.

## gate.x4_build
Reports the running X4 build and, for a later build, how many 9.00 addresses its table could not map (and the first
one), both ways. The probe logs them so an unmapped address shows up in every run.
