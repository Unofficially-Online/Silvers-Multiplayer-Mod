/* Pilot inputs in their original order around native and device input. */

#include "players/input/pilot_inputs/shared.h"
#include "players/input/pilot_inputs/presence.h"
#include "players/input/pilot_inputs/join_window.h"
#ifndef X4MP_RUST_PILOT_INPUTS /* The record codec and targets. */
#include "players/input/pilot_inputs/record.h"
#endif
#include "players/input/pilot_inputs/arm.h"
#include "players/input/pilot_inputs/resolve.h"
#include "players/input/pilot_inputs/staging.h"
#include "players/input/pilot_inputs/controls.h"
#include "players/input/pilot_native.h"
#include "players/input/pilot_inputs/pass.h"
#include "players/input/pilot_device.h"
#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: proposal_read.rs */
#include "players/input/pilot_inputs/capture.h"
#endif
#ifndef X4MP_RUST_PILOT_INPUTS
#include "players/input/pilot_inputs/status.h"
#endif
