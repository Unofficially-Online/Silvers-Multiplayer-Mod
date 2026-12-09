//! Own throttle: the own set speed, boost and travel drive show on the HUD in the frame of the key. A control reaches
//! the simulation a delay after its capture, so the speed bar lagged the key and the drawn ship: this steps X4's
//! throttle rules, with step sizes it fits as it goes, through the own records not yet applied, and answers the
//! HUD's GetPlayerSpeed with the result (the hook stays C: c_kept.h); own_predict's drawn ship follows it.
//! Turn on: native_gate_own_throttle (needs own_predict 'present'). Display only. Limits: the own slot only.
//! History: docs/native/history/own_throttle.md
mod abstain_resolve;
mod bank_read;
mod c_api;
mod channels_resolve;
mod clock_read;
mod confirmations_count;
mod fits_compute;
mod frame_latch;
mod levels_latch;
mod lua_export;
mod model_latch;
mod module_arm;
mod module_restore;
mod motion_compute;
mod pins_verify;
mod records_read;
mod row_write;
mod setpoint_compute;
mod slope_latch;
mod speed_resolve;
mod state;
mod status_write;
mod types;
