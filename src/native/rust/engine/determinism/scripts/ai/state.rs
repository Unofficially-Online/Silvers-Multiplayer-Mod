//! Private per-actor data. C owns the flags, counters, entry words and both thread-local heads.
use super::types::{ACTORS, Sample};

/// Fixture samples kept from one call to the next.
#[repr(C, align(16))]
pub struct State {
    /// The UI thread updates these on interpreter entry and return and reads them in gate.ai.
    pub samples: [Sample; ACTORS],
}

/// The script samples start empty.
pub static STATE: State = State { samples: [const { Sample::new() }; ACTORS] };
