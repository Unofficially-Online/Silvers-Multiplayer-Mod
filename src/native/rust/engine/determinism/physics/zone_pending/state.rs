//! The UI thread installs and restores each half independently.
use x4::{Cell, Flag};

/// Half passes whose lock calls are redirected.
pub const SITES: usize = 2;

/// One site, including the bytes needed for a later retry or restore.
pub struct Call {
    /// Set on a successful swap and cleared only by a successful restore.
    pub installed: Flag,
    /// The original indirect call through the import slot.
    pub original: Cell<[u8; 6]>,
    /// The direct call to the page stub.
    pub patched: Cell<[u8; 5]>,
}

impl Call {
    /// A site that has never been redirected.
    const fn empty() -> Self {
        Self { installed: Flag::new(false), original: Cell::new([0; 6]), patched: Cell::new([0; 5]) }
    }
}

/// Both lock calls in pass order.
#[repr(C, align(16))]
pub struct State {
    /// Only the UI thread changes the site records.
    pub calls: [Call; SITES],
}

/// No redirects before Lua arms the pass.
pub static STATE: State = State { calls: [const { Call::empty() }; SITES] };

/// Number of redirects currently owned by the module.
pub fn installed() -> usize {
    STATE.calls.iter().filter(|call| call.installed.is_set()).count()
}
