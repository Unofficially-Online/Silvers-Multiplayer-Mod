# Gate Lua inputs: history

The module: `src/native/engine/core/gate_lua_inputs.h` (was `lockstep_gate_lua_inputs.h`).

## Protocol 4 inputs
With a permit window of k ticks the inputs of s.inputs are the proposals sealed at tick issued-1-k (s.inputs_tick).
For the first k ticks of a session (issued <= k) there is no such tick: s.inputs_tick is absent and every blob empty.
