//! What interrupt origin keeps: whether the portable callers are on, and the known call sites.
use x4::{Cell, Flag};

use super::types::{CALLSITES, Callsite};

/// The module's state. Prepared on the UI thread; read on X4's threads by interrupt.h and the registry traces.
#[repr(C, align(16))]
pub struct State {
    /// Portable callers on: set by prepare (and C tests); a failed check later clears it only through prepare.
    pub ready: Flag,
    /// The known call sites (constant; C tests read and copy their bytes).
    pub callsites: Cell<[Callsite; 9]>,
}

/// The one state.
pub static STATE: State = State { ready: Flag::new(false), callsites: Cell::new(CALLSITES) };
