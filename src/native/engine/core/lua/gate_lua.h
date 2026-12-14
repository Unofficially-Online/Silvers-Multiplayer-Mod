/* Gate (Lua), core/gate.c's ported parts: with the parts in Rust, their Lua methods under the C names
 * (rust_lua.h); in the C build the shell's type checks, which see every C name of the parts here, after the
 * last part. core/gate.c includes this file before luaopen_x4lan_gate (the method list stays there). */
#ifndef X4MP_RUST_GATE /* the C Lua methods; Rust: rust_lua.h */
/* The C build: the parts' Lua methods stand in core/gate.c and its parts. */
#ifdef X4MP_RUST_SHELL_CHECK
#include "core/gate/rust_check.h"
#endif
#else
#include "core/gate/rust_lua.h"
#endif
