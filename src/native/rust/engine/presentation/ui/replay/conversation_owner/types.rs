//! The module's own numbers and the types of X4's functions the conversation owner wraps.
use core::ffi::c_int;

use x4::c::Opaque;

/// The four conversation events: started, next_section, returned, finished (CVO_EVENTS).
pub const EVENTS: usize = 4;
/// Ticks a start holds the conversation while the manager stays idle (CVO_GRACE).
pub const GRACE: u32 = 150;
/// Ticks an answer holds the conversation while nothing starts, about a second (CVO_ANSWER_GRACE).
pub const ANSWER_GRACE: u32 = 30;
/// The conversation manager's idle state (CVO_IDLE).
pub const IDLE: c_int = 1;
/// The finished event's row in the events table (CVO_FINISHED).
pub const FINISHED: usize = 3;
/// Ticks after a release in which a finished event is the ended owner's (CVO_ENDED).
pub const ENDED: u64 = 2;

/// An event's dispatch (event, listener, source, time) (cvo_dispatch_fn).
pub type DispatchFn = extern "C" fn(Opaque, Opaque, Opaque, f64) -> u64;
/// The dialog listener's start (listener, source, time) (cvo_dialog_fn).
pub type DialogFn = extern "C" fn(Opaque, Opaque, f64);
/// The UI object's menu open (ui, name, c, d) (cvo_menu_fn).
pub type MenuFn = extern "C" fn(Opaque, Opaque, Opaque, Opaque) -> u64;
/// The manager's state reader (state, current): ui_missions' uimis_conv_state, or a test's (cvo_state).
pub type StateFn = extern "C" fn(&mut c_int, &mut c_int) -> c_int;

/// How many ticks a queued conversation can wait for its started event.
pub const MD_PENDING: u64 = 30;
/// X4's script action (action, state, frame).
pub type ExecuteFn = extern "C" fn(Opaque, Opaque, Opaque) -> u64;
