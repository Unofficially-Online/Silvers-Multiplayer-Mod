//! Foot predict: this client's own walk answers its keys and the mouse at once, despite the input delay. The own
//! camera is drawn along the path the pending inputs take it (X4's walking rules and what the steps teach), eased
//! back to the simulation as the inputs land. Display only: it writes nothing X4 or the simulation reads.
//! Turn on: native_gate_foot_predict = 'present' (default) | 'observe'. Limits: a crouch's eye height, a jump's rise
//! and the interaction pick come at the delay. History: docs/native/history/foot_predict.md
// The faithful step keeps C's index loops, ternary clamps (NaN passes through as in C), `!(x > y)` tests and
// C's own decimal literals (0.6931471806 is not LN_2): the operation order is what the bit-identity proof checks.
#![allow(
    clippy::needless_range_loop,
    clippy::manual_clamp,
    clippy::neg_cmp_op_on_partial_ord,
    clippy::approx_constant
)]
mod c_api;
mod guard_compute;
mod lua_export;
mod model_compute;
mod mouse_read;
mod path_compute;
mod poses_compute;
mod predict_arm;
mod records_decode;
mod spread_draw;
mod state;
mod status_write;
mod steps_latch;
mod types;
