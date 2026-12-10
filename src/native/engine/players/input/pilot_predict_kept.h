/* Pilot predict's parts still in C in both builds (players/input/pilot_predict.h; its Rust twin under
 * src/native/rust/engine/players/input/pilot_predict). A part ported to Rust stays at its place here inside
 * the module's switch, so the C order of the whole unit stays the same and its C is compiled only in the C
 * build. */

#ifndef X4MP_RUST_PILOT_PREDICT /* Rust: pilot_predict/state.rs */
#include "players/input/pilot_predict/state.h"
#endif
#include "players/input/pilot_predict/present_state.h"
#ifndef X4MP_RUST_PILOT_PREDICT /* Rust: pilot_predict/rotation_compose.rs, pose_measure.rs */
#include "players/input/pilot_predict/pose.h"
#endif
#ifndef X4MP_RUST_PILOT_PREDICT /* Rust: pilot_predict/model_fit.rs, model_run.rs */
#include "players/input/pilot_predict/model.h"
#endif
#ifndef X4MP_RUST_PILOT_PREDICT /* Rust: pilot_predict/display_smooth.rs */
#include "players/input/pilot_predict/display.h"
#endif
#ifndef X4MP_RUST_PILOT_PREDICT /* Rust: pilot_predict/pending_parse.rs, targets_future.rs */
#include "players/input/pilot_predict/records.h"
#endif
#ifndef X4MP_RUST_PILOT_PREDICT /* Rust: pilot_predict/pose_read.rs, view_read.rs, view_verify.rs */
#include "players/input/pilot_predict/sample.h"
#endif
#include "players/input/pilot_predict/view_write.h"
/* Rust: pilot_predict/slot_compute.rs, prediction_verify.rs, camera_count.rs, prediction_arm.rs,
 * limits_set.rs */
#ifndef X4MP_RUST_PILOT_PREDICT
#include "players/input/pilot_predict/frame.h"
#endif
#include "players/input/pilot_predict/present.h"
#ifndef X4MP_RUST_PILOT_PREDICT /* Rust: pilot_predict/status_write.rs */
#include "players/input/pilot_predict/status.h"
#endif
