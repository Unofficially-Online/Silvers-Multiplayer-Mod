//! Shared wire records and the saved identities in the Windows exporter.
use x4::{Address, c::Opaque};

pub use super::super::portable_state::types::{ACTORS, Actor, Bank, CAPACITY, COVERAGE, Frame, NAME_SIZE};
pub use super::super::portable_transport::types::{Banks, Hold, TICK_LIMIT};

/// Capacity of the saved-to-runtime table allocated at configuration.
pub const ENTRIES: usize = 4_194_304;
/// Maximum probes per insertion or lookup.
pub const PROBES: usize = 256;
/// The fixture requires the original simulation rate.
pub const RATE: u32 = 60;
/// Twelve 16-digit identifiers separated by eleven commas.
pub const MANIFEST_BYTES: usize = 17 * ACTORS - 1;

/// One fixture slot, ordered by saved ID for capture.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Identity {
    /// The manifest ID.
    pub saved: u64,
    /// The runtime ID observed on import.
    pub runtime: u64,
    /// The imported ship.
    pub object: Address,
    /// Original one-based position in the manifest.
    pub slot: u32,
    /// Exactly one import is required.
    pub imports: u32,
}

/// An occupied entry maps a saved ID to exactly one runtime ID.
#[repr(C)]
pub struct Inverse {
    /// Zero marks the first vacant entry in a run.
    pub saved: u64,
    /// World identity in the current process.
    pub runtime: u64,
}

/// Caller state that must remain valid throughout the capture.
#[derive(Clone, Copy)]
pub struct Boundary {
    /// The original frame pointer.
    pub frame: Opaque,
    /// Loading flag at the frame gate.
    pub loading: u8,
}

/// Start with space for the two samples before each is cleared by the sampler.
pub fn empty_frame() -> Frame {
    Frame {
        contract: [0; 32],
        tick: 0,
        game: 0,
        calls: 0,
        returns: 0,
        receipt_tick: 0,
        commands: [0; 2],
        actors: core::array::from_fn(|_| Actor {
            saved: 0,
            parent: 0,
            hull: 0,
            fixture_slot: 0,
            present: 0,
            kind: 0,
            controller: 0,
            coverage: 0,
            macro_name: [0; NAME_SIZE],
            owner: [0; NAME_SIZE],
            active: empty_bank(),
            other: empty_bank(),
        }),
    }
}

/// Both banks begin with no transforms or references.
fn empty_bank() -> Bank {
    Bank { transform: [0; 12], refs: [0; 2] }
}
