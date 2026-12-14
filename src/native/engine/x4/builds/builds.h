/* The gate unit shares one build map and memo with its Rust modules. */
#ifndef X4MP_RUST_BUILDS /* the C module; Rust: src/native/rust/engine */
#include "x4/builds/builds/c_original.h"
#ifdef X4_RUST_BRIDGE
#include "x4/builds/builds/c_kept_file.h"
#endif
#ifdef X4MP_RUST_SHELL_CHECK
#include "x4/builds/builds/rust_check.h"
#endif
#else
#include "x4/builds/builds/rust.h"
#endif
