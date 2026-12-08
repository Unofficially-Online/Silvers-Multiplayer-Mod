# Gate common: history

The module: `src/native/engine/core/gate_common.h` (was `lockstep_gate_common.h`).

## Why it exists
The Windows and the Linux gate are separate translation units. The helpers both need (the relay address parser for
native_gate_relay_host and the hex checks of tokens and digests) are kept here once, included at one fixed point of
each unit.
