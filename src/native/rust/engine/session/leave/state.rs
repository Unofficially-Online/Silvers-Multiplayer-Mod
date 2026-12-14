//! The pin, the world's latch, the universe seen first and the relay's once-flag (C's leave_* statics).
use x4::c::Opaque;
use x4::{AtomicI32, AtomicI64, Cell};

/// The leave module's state.
#[repr(C, align(16))]
pub struct State {
    /// 0 not looked yet, 1 X4's code is the expected one, -1 it is not (leave_pin; main thread, tests).
    pub pin: Cell<i32>,
    /// X4's teardown was seen by the main thread's frame wait (leave_went; Interlocked).
    pub went: AtomicI32,
    /// NGLEAVE was sent (leave_told; Interlocked, once per process).
    pub told: AtomicI32,
    /// g_Universe at the session's first frames (leave_universe; the frame hook, main thread).
    pub universe: Cell<Opaque>,
    /// NGBUSY datagrams sent (leave_busy_sent; Interlocked, the step watch's thread).
    pub busy_sent: AtomicI64,
}

/// The one instance.
pub static STATE: State = State {
    pin: Cell::new(0),
    went: AtomicI32::new(0),
    told: AtomicI32::new(0),
    universe: Cell::new(Opaque::NULL),
    busy_sent: AtomicI64::new(0),
};
