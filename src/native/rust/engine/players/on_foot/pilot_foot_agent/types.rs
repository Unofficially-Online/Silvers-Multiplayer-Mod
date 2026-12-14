//! Foot agent's own limits and its per-slot record (C: PFAGENT_DEPTH, PFAGENT_AGENTS_MAX, pfagent_place).
use x4::Cell;

/// The last slot (pilot_inputs' PILOT_SLOTS; the Rust name differs, FAQ S30).
pub const LAST_SLOT: u32 = 8;
/// Our limit on the cache map's depth (PFAGENT_DEPTH).
pub const MAP_DEPTH: u32 = 64;
/// Our limit on a crowd's agent count (PFAGENT_AGENTS_MAX).
pub const AGENTS_LIMIT: i32 = 4096;

/// Where a slot's agent was last its own (C: pfagent_place): the UI thread, before the slot's Move.
#[repr(C)]
pub struct Place {
    /// The walkable's runtime ID.
    pub walk: Cell<u64>,
    /// The agent's index in that walkable's crowd.
    pub index: Cell<i32>,
    /// 1 when walk and index are set.
    pub known: Cell<i32>,
}
x4::cell_struct!(Place { walk, index, known });

impl Place {
    /// A cleared place (a static's initial value).
    pub const fn new() -> Self {
        Self { walk: Cell::new(0), index: Cell::new(0), known: Cell::new(0) }
    }

    /// Zero every field (C's memset of pfagent_where at install).
    pub fn clear(&self) {
        self.walk.set(0);
        self.index.set(0);
        self.known.set(0);
    }
}
