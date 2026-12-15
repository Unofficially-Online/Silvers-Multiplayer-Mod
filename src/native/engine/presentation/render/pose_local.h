/* Pose local (performance, client-local, display only): characters this PC did not queue for drawing get X4's
 * pass-1 attachment copy and bounds once every K visits (X4's motion update, clocks and flags every visit).
 * The module is Rust only (src/native/rust/engine/presentation/render/pose_local): this C module has empty
 * entries, so a C build leaves X4's code as it is and the Lua methods answer nil.
 * Turn on: native_gate_pose_local ('count' or 'on'); needs a build with the Rust module selected
 * (--rust-modules presentation/render/pose_local). Owner: perf-scene-2. */

#define POSE_LOCAL_STOP_REASON 271u /* the session stops when the module asks (tick body) */

#ifndef X4MP_RUST_POSE_LOCAL /* the C module; Rust: src/native/rust/engine */
/* Entry points.
 *   pose_local_install(flags), pose_local_stop_due(), pose_local_restore()   core's INSTALLS / tick / finish rows
 *   lua_pose_local, lua_pose_local_status                                    gate.pose_local / _status */

#ifndef LOCKSTEP_POSE_LOCAL_H
#define LOCKSTEP_POSE_LOCAL_H
static inline int pose_local_install(int flags) {
    (void)flags;
    return 0;
}
static inline int pose_local_stop_due(void) {
    return 0;
}
static inline void pose_local_restore(void) {
}
#endif
#else
#include "presentation/render/pose_local/rust.h"
#endif
