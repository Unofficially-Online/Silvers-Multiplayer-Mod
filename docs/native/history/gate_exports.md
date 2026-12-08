# Gate exports: history

The module: `src/native/engine/core/gate_exports.h` (was `lockstep_gate_exports.h`).

## Configuration before the start, repeated after a reload
The wire and the window are set before start or boot. A snapshot load reloads the UI and the probe repeats its
configuration, so after the start a call returns 1 only for the values already in force. A fixed window
(x4gate_lookahead) replaces protocol 5 before the start; after it, it never matches it.
