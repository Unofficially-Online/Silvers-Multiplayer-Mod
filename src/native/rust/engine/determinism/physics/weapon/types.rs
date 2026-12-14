//! The gun record also used by bullet creation. Actor and upgrade slot numbers start at one.
use x4::Cell;
use x4::c::Opaque;

/// Registry capacity including dynamically assigned ships.
pub const ACTORS: usize = 30;
/// Upgrade slots per actor.
pub const SLOTS: usize = 32;
/// The original Move signature shared by weapons and bullets.
pub type Move = extern "C" fn(Opaque);

/// A registered gun or the caller's own sample. Move updates the counters on the frame thread.
#[repr(C)]
pub struct Sample {
    /// Registered gun or launcher, null in an unused slot.
    pub object: Cell<Opaque>,
    /// Runtime ID to reject a reused address.
    pub id: Cell<u64>,
    /// Tick of the most recent Move.
    pub tick: Cell<u64>,
    /// Calls within this tick.
    pub calls: Cell<u64>,
    /// Word sampled just before Move.
    pub rng_before: Cell<u64>,
    /// Word on normal return.
    pub rng_after: Cell<u64>,
    /// Lifetime count of registered bullets, advanced at creation.
    pub spawns: Cell<u64>,
}
x4::cell_struct!(Sample { object, id, tick, calls, rng_before, rng_after, spawns });
