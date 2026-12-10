//! The module's numbers and its one record type (C's attention/types.h).
use x4::Cell;
use x4::thunk::Slot;

/// The thunk slot X4's timer entry jumps into: X4's copied prologue first, our dispatch jump after it.
pub const TIMER_SLOT: Slot = Slot::at(576);
/// The seed domain of a fixture actor's call ("ATTENTIO").
pub const FIXTURE_DOMAIN: u64 = 0x4154_5445_4e54_494f;
/// The seed domain of every other object's call ("ATTALLKY", C's ATTENTION_ALL_DOMAIN).
pub const OBJECTS_DOMAIN: u64 = 0x4154_5441_4c4c_4b59;
/// Entries of the key table (C's ATTENTION_ALL_TABLE); a power of two.
pub const KEYS_MAX: usize = 262_144;
/// Entries of the table of objects without a portable key (C's ATTENTION_ALL_UNMAPPED); a power of two.
pub const UNMAPPED_MAX: usize = 4096;
/// Fixture actor slots (the registry's ACTOR_CAPACITY; compared with C at start).
pub const ACTOR_SLOTS: usize = 30;
/// The `jmp rel32` opcode the entry's patched word starts with.
pub const JUMP_REL32: u8 = 0xe9;
/// The `nop` after the jump in the patched word.
pub const NOP: u8 = 0x90;
/// The bytes of the entry the compare-and-swap writes.
pub const ENTRY_WORD_BYTES: usize = 8;

/// One fixture actor's last refresh (C's attention_sample): written by the frame thread, read by gate.attention.
#[repr(C)]
pub struct Sample {
    /// The tick of the last call.
    pub tick: Cell<u64>,
    /// Calls in that tick.
    pub calls: Cell<u64>,
    /// The thread's game time of the last call (the double's bits).
    pub time: Cell<u64>,
    /// The random word before X4's call.
    pub before: Cell<u64>,
    /// The random word after X4's call.
    pub after: Cell<u64>,
    /// The object's next due before the call (the double's bits).
    pub due_before: Cell<u64>,
    /// The object's next due after the call (the double's bits).
    pub due_after: Cell<u64>,
    /// The object's attention level before the call.
    pub level_before: Cell<u32>,
    /// The object's attention level after the call.
    pub level_after: Cell<u32>,
    /// 1 when this call was the actor's first admitted one (its due was set one step back).
    pub initialized: Cell<u32>,
}
x4::cell_struct!(Sample {
    tick,
    calls,
    time,
    before,
    after,
    due_before,
    due_after,
    level_before,
    level_after,
    initialized
});

impl Sample {
    /// A sample before any call (C's zero-initialised array element).
    pub const fn zero() -> Self {
        Self {
            tick: Cell::new(0),
            calls: Cell::new(0),
            time: Cell::new(0),
            before: Cell::new(0),
            after: Cell::new(0),
            due_before: Cell::new(0),
            due_after: Cell::new(0),
            level_before: Cell::new(0),
            level_after: Cell::new(0),
            initialized: Cell::new(0),
        }
    }
}
