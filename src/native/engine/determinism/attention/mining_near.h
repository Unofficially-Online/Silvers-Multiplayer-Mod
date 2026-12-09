/* Mining near: is a latched view point within 50 km of the position an AI mining search asks about.
 * X4's search finds nothing for a miner while a camera is that near; the mining group asks the ships.
 * Use it for that one test; the Windows region camera and the frozen Linux gate both include this file.
 * Turn on: native_gate_mining_camera = 'view', with native_gate_view_points; on in every session.
 * Limits: the arithmetic must stay the same in both gates, so change it in both or not at all.
 * History: docs/native/history/mining_near.md */

#ifndef X4MP_RUST_MINING_NEAR /* the C module; Rust: src/native/rust/engine */
/* Entry points (both called by region_camera.h's rc_mining_near and linux/gate_mining_camera.h).
 *   rc_mining_dist2(f, v, pos)  inside X4's region object search, through the mining group's jump thunk
 *   rc_mining_is_near(best)     right after the loop over the view points
 * f and v are the frame's and the view point's transforms into the cluster at the same time (a translation,
 * then three rows); pos is the requested position in the frame. */

#ifndef LOCKSTEP_MINING_NEAR_H
#define LOCKSTEP_MINING_NEAR_H
#include "determinism/attention/mining_near/types.h"

/* ---- Distance (single precision, the same expressions in both gates) ---- */

/* The view point's offset from the frame, in the frame's rows, minus pos, squared. */
static float rc_mining_dist2(const float f[16], const float v[16], const float pos[3]) {
    const float dx = v[0] - f[0], dy = v[1] - f[1], dz = v[2] - f[2];
    const float lx = dx * f[4] + dy * f[5] + dz * f[6] - pos[0],
                ly = dx * f[8] + dy * f[9] + dz * f[10] - pos[1],
                lz = dx * f[12] + dy * f[13] + dz * f[14] - pos[2];
    return lx * lx + ly * ly + lz * lz;
}
/* best: the smallest squared distance of the candidates, negative without one. */
static int rc_mining_is_near(float best) {
    return best >= 0 && best < RC_MINING_NEAR_SQ;
}
#endif
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/attention/mining_near/rust_check.h"
#endif
#else
#include "determinism/attention/mining_near/rust.h"
#endif
