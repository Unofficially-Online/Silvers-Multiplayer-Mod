//! What the Rust parts keep of their own: gate.sha256's algorithm provider (C's digest_alg: while the part is
//! Rust it leaves core/gate/state.h and test_digest reads this field under that name). UI thread only.
use x4::Cell;
use x4::crypto::Sha256Algorithm;

/// The Rust parts' state (C's file-scope variables they alone use, in C's order).
#[repr(C, align(16))]
pub struct State {
    /// gate.sha256's SHA-256 provider, opened on the first digest and kept for the process (None before).
    pub digest_alg: Cell<Option<Sha256Algorithm>>,
}

/// The one state.
pub static STATE: State = State { digest_alg: Cell::new(None) };
