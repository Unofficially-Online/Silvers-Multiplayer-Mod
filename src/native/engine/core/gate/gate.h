/* Gate, the Rust switch of core/gate.c's ported parts (X4MP_RUST_GATE; the card's part plan): the Rust
 * shell's functions under their C names, before the first part. A ported part keeps its C in its own file
 * under #ifndef X4MP_RUST_GATE; the include skeleton, the method list and the state (state.h) stay C. */
#ifndef X4MP_RUST_GATE /* the C module; Rust: src/native/rust/engine */
/* The C build: each part's C stands in its own file. */
#else
#include "core/gate/rust.h"
#endif
