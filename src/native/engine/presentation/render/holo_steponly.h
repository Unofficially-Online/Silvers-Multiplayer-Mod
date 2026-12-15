/* Holo maps on step frames only (performance, client-local, display only): a holo map (the HUD's minimap and
 * radar; mode 2 also a menu's map) already prepared at this gate tick is not prepared again in a frame drawn
 * between two steps; X4 shows the picture its render target holds. The module is Rust only
 * (src/native/rust/engine/presentation/render/holo_steponly): this C module has empty entries, so a C build leaves
 * X4's code as it is and the Lua methods answer nil.
 * Turn on: native_gate_holo_steponly (1 HUD, 2 all); needs a build with the Rust module selected
 * (--rust-modules presentation/render/holo_steponly). Owner: perf-frame-2. */

#define HOLO_STEPONLY_STOP_REASON 270u /* the session stops when the module asks (tick body) */

#ifndef X4MP_RUST_HOLO_STEPONLY /* the C module; Rust: src/native/rust/engine */
/* Entry points.
 *   holo_steponly_install(flags), holo_steponly_stop_due(), holo_steponly_restore()   core's INSTALLS / tick / finish
 *   holo_steponly_status(out, capacity)                                                the HOLO_STEPONLY row
 *   lua_holo_steponly, lua_holo_steponly_status                                        gate.holo_steponly / _status */

#ifndef LOCKSTEP_HOLO_STEPONLY_H
#define LOCKSTEP_HOLO_STEPONLY_H
static inline int holo_steponly_install(int flags) {
    (void)flags;
    return 0;
}
static inline int holo_steponly_stop_due(void) {
    return 0;
}
static inline void holo_steponly_restore(void) {
}
static inline int holo_steponly_status(char *out, size_t capacity) {
    (void)out;
    (void)capacity;
    return 0;
}
#endif
#else
#include "presentation/render/holo_steponly/rust.h"
#endif
