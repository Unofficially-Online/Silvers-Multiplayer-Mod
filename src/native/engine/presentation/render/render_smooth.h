/* Render smooth watch (diagnostic, off by default): which things on screen move in every drawn frame.
 * X4 draws more frames than the 30 steps a second; this tells which objects still move only once a step.
 * Each step it samples the simulated poses; each frame it compares what is drawn with the last frame, by
 * category: the camera's move and turn, its zone, far zones, the camera's chain, and bullets.
 * Turn on: native_gate_render_smooth_watch = true (needs native_gate_render_rng_split).
 * Limits: reads only; up to 384 moving objects a category. Read the rows with tools/dev/render_smooth.py.
 * History: docs/native/history/render_smooth.md */

#ifndef X4MP_RUST_RENDER_SMOOTH /* the C module; Rust: src/native/rust/engine */
/* Entry points (the Lua surface is presentation/render/lua/render_display_lua.h).
 *   rsm_arm(on)                       gate.render_smooth: any time (UI thread)
 *   rsm_sample()                      render_rng.h: slot 10's entry of a step frame, before the layers
 *   rsm_frame()                       players/slots/pilot_present.h pres_render_call: before X4's slot 10
 *   rsm_status(out, capacity, part)   gate.render_smooth_status(part): part 0 the
 *                                     RENDER_SMOOTH row, parts 1..RSM_CATS one RENDER_SMOOTH_CAT row each */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_render_smooth_watch   diagnostic, off */

#include "presentation/render/render_smooth/types.h"
#include "presentation/render/render_smooth/sample.h"
#include "presentation/render/render_smooth/note.h"
#include "presentation/render/render_smooth/frame.h"
#include "presentation/render/render_smooth/status.h"
#else
#include "presentation/render/render_smooth/rust.h"
#endif
