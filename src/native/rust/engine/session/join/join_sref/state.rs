//! What join sref keeps. The saver's thread notes during its join save (counters by Interlocked, as C); the main
//! thread runs the joiner's load and admission; the status row reads without a lock (as C). The two buffers' C
//! pointers stay C variables (join_sref/c_shared.h: tests set them in place).
use x4::{AtomicI32, AtomicU32, Cell, Flag};

/// The module's state (C's join_sref.h statics).
#[repr(C, align(16))]
pub struct State {
    /// gate.join_sref(on): the save notes and the load takes (Lua, tests).
    pub on: Flag,
    /// Notes the saver's writers handed in, also past the buffer's end (the hook on the saver's thread).
    pub count: AtomicI32,
    /// 1: a note was lost (the buffer full or a value unreadable): the notes are not the package's.
    pub over: AtomicI32,
    /// The saver's thread while its join save runs, 0 otherwise (save_begin, save_end).
    pub saver_thread: AtomicU32,
    /// The last join save ran with both writers taken and lost no note (save_end; package_write clears it).
    pub saved: Flag,
    /// The package's notes the joiner's load uses (load_begin, load_end).
    pub received_count: Cell<u32>,
    /// Where each kind (rotation, position) stands in the package's notes (apply_note).
    pub received_at: Cell<[u32; 2]>,
    /// 1 while the joiner's load runs with the readers taken (load_begin, load_end).
    pub reading: AtomicI32,
    /// Values each reader built (rotation, position).
    pub read: Cell<[u64; 2]>,
    /// Values given their note's bits (rotation, position).
    pub set: Cell<[u64; 2]>,
    /// Values with no fitting note within AHEAD, or unreadable.
    pub apart: Cell<u64>,
    /// Values past the package's last note of their kind.
    pub short: Cell<u64>,
    /// Notes passed over to reach a fitting one.
    pub skipped: Cell<u64>,
}

/// The one state.
pub static STATE: State = State {
    on: Flag::new(false),
    count: AtomicI32::new(0),
    over: AtomicI32::new(0),
    saver_thread: AtomicU32::new(0),
    saved: Flag::new(false),
    received_count: Cell::new(0),
    received_at: Cell::new([0; 2]),
    reading: AtomicI32::new(0),
    read: Cell::new([0; 2]),
    set: Cell::new([0; 2]),
    apart: Cell::new(0),
    short: Cell::new(0),
    skipped: Cell::new(0),
};

/// `values[index]` one higher (C's `++values[index]`, wrapping).
pub fn count_up(values: &Cell<[u64; 2]>, index: usize) {
    let mut all = values.get();
    all[index] = all[index].wrapping_add(1);
    values.set(all);
}
