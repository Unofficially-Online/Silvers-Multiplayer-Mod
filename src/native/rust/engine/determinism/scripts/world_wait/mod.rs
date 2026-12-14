//! World wait: the hook on X4's restore of a saved AI Wait (WaitAction's Reattach). While a save loads X4
//! re-evaluates every saved Wait's random duration; the AI wait RNG (ai_wait_rng, on in every session) installs
//! the entry patch and keys each call through this module's thunk stub and entry. The guard read of one restore,
//! the entry swap and its restore at the stop, the stub on the thunk page and the image pins checked before the
//! patch. The installation state and the pin list stay C's (c_shared.h, world_wait_pins.h: ai_wait_rng and the
//! tests read them by name). C: determinism/scripts/world_wait.h + world_wait_pins.h; card
//! RESHAPE/inventory/port/cards/determinism-scripts-world_wait.md. History: docs/native/history/world_wait.md
mod c_api;
mod entry_swap;
mod pins_verify;
mod thunk_build;
mod types;
mod waits_read;
