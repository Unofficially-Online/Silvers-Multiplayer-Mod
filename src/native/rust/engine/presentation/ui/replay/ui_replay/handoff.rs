//! Stage 4a measurement only. An isolated worker echoes a sequence and the admitted tick through
//! two auto-reset events. It receives no object, Lua state, game pointer or simulation work. The UI
//! still runs once on the original thread regardless of the reply or the availability of a worker.
use core::sync::atomic::Ordering::{Acquire, Relaxed, Release};

use x4::thread::{self, Handle, WAIT_SIGNALLED, WAIT_TIMED_OUT};
use x4::{Address, AtomicU32, AtomicU64, Global, Row, gate, net, os};

/// The event pair lives from before thread start until the join. Only the UI thread writes it.
static EVENTS: Global<Option<(Handle, Handle)>> = Global::new(None);
/// The worker handle, joined at replay restore.
static WORKER: Global<Option<Handle>> = Global::new(None);
/// Stop requested, also checked periodically in case the wake fails.
static STOP: AtomicU32 = AtomicU32::new(1);
/// Request serial. A stale reply cannot satisfy a later request, even for the same tick.
static SENT: AtomicU64 = AtomicU64::new(0);
/// Last request seen by the worker.
static RECEIVED: AtomicU64 = AtomicU64::new(0);
/// The one input word published before the request serial.
static INPUT: AtomicU64 = AtomicU64::new(0);
/// The single reply word published before the completion serial.
static OUTPUT: AtomicU64 = AtomicU64::new(0);
/// An incorrect serial, wrong tick, timeout or failed worker creation disables the measurement.
static FAILED: AtomicU32 = AtomicU32::new(0);
/// Total round-trip time for the shadow requests.
static NS: AtomicU64 = AtomicU64::new(0);
/// Worst round-trip time.
static MAX_NS: AtomicU64 = AtomicU64::new(0);

/// No engine or Lua entry is legal here. Wait with a finite timeout so stop never requires a wake.
extern "system" fn echo(_: Address) -> u32 {
    let Some((request, reply)) = EVENTS.get() else {
        return 1;
    };
    while STOP.load(Acquire) == 0 {
        match request.wait(100) {
            WAIT_TIMED_OUT => continue,
            WAIT_SIGNALLED => {}
            _ => return 1,
        }
        if STOP.load(Acquire) != 0 {
            break;
        }
        let serial = SENT.load(Acquire);
        OUTPUT.store(INPUT.load(Relaxed), Relaxed);
        RECEIVED.store(serial, Release);
        if !reply.set() {
            return 1;
        }
    }
    0
}

/// Allocate both events before the worker can observe them. Clean up every partial start.
fn start() -> bool {
    let Some(request) = thread::event_create(false, false) else {
        return false;
    };
    let Some(reply) = thread::event_create(false, false) else {
        request.close();
        return false;
    };
    EVENTS.set(Some((request, reply)));
    STOP.store(0, Release);
    let Some(worker) = thread::start(0, echo, Address::NULL, 0) else {
        restore();
        return false;
    };
    WORKER.set(Some(worker));
    true
}

/// Only an explicit shadow request can start the worker.
pub(super) fn install() {
    if EVENTS.get().is_some() {
        return;
    }
    FAILED.store(0, Relaxed);
    let mut value = [0; 8];
    if net::environment_variable(c"X4MP_UI_HANDOFF", &mut value) != 6 || &value[..6] != b"shadow" {
        return;
    }
    for item in [&SENT, &RECEIVED, &NS, &MAX_NS] {
        item.store(0, Relaxed);
    }
    FAILED.store(u32::from(!start()), Relaxed);
}

/// Send one immutable word at the outer Move, with the original thread still responsible for the UI.
pub(super) fn sample() {
    if STOP.load(Acquire) != 0 || FAILED.load(Relaxed) != 0 || !gate::on_frame_thread() {
        return;
    }
    let Some((request, reply)) = EVENTS.get() else {
        return;
    };
    let error = os::last_error();
    let tick = gate::tick();
    let start = os::now_ns();
    INPUT.store(tick, Relaxed);
    let serial = SENT.fetch_add(1, Release).wrapping_add(1);
    if !request.set()
        || reply.wait(100) != WAIT_SIGNALLED
        || RECEIVED.load(Acquire) != serial
        || OUTPUT.load(Relaxed) != tick
    {
        FAILED.store(1, Relaxed);
    }
    let time = os::now_ns().saturating_sub(start);
    NS.fetch_add(time, Relaxed);
    MAX_NS.fetch_max(time, Relaxed);
    os::set_last_error(error);
}

/// Stop, wake and join before releasing either event. The worker holds no gate lock.
pub(super) fn restore() {
    STOP.store(1, Release);
    if let Some((request, reply)) = EVENTS.get() {
        if let Some(worker) = WORKER.get() {
            request.set();
            if worker.wait(thread::WAIT_FOREVER) != WAIT_SIGNALLED {
                FAILED.store(1, Relaxed);
                return;
            }
            worker.close();
            WORKER.set(None);
        }
        request.close();
        reply.close();
        EVENTS.set(None);
    }
}

/// Measure the hand-off separately from any UI work.
pub(super) fn status(row: &mut Row<'_>) {
    if EVENTS.get().is_some() || FAILED.load(Relaxed) != 0 {
        row.u64("handoff", SENT.load(Relaxed));
        row.uint("handoff_failed", FAILED.load(Relaxed));
        row.u64("handoff_ns", NS.load(Relaxed));
        row.u64("handoff_max_ns", MAX_NS.load(Relaxed));
    }
}
