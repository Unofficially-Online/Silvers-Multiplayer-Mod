//! What foot transport keeps: X4's functions (set at install on the UI thread; a C test may set its own), the carry
//! site's call as written, the noted travels and the slot whose event is being dispatched (main thread). The
//! installed flag and the counters are C's, declared in pilot_foot_body's c_shared.h (its status row prints them).
use x4::Cell;

use super::types::{ConnectionFn, RelativeFn, RoomFn, WAITS, Wait};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// X4's transform at a connection (pftr_connection).
    pub connection: Cell<Option<ConnectionFn>>,
    /// X4's GetTransformRelativeTo (pftr_relative; pilot_foot_doors and the Lua place reading call it too).
    pub relative: Cell<Option<RelativeFn>>,
    /// X4's room change at an offset (pftr_room_handler).
    pub room_handler: Cell<Option<RoomFn>>,
    /// The carry call site's bytes as written (pres_site_install fills it; its uninstall compares it).
    pub site_patched: Cell<[u8; 5]>,
    /// The noted travels.
    pub waits: [Wait; WAITS],
    /// The slot whose event is being dispatched, 0 none (main thread).
    pub current: Cell<u32>,
}

/// The one state.
pub static STATE: State = State {
    connection: Cell::new(None),
    relative: Cell::new(None),
    room_handler: Cell::new(None),
    site_patched: Cell::new([0; 5]),
    waits: [const { Wait::new() }; WAITS],
    current: Cell::new(0),
};
