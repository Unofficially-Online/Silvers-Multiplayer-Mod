//! A scoped worker pool as deflate's gzd_gzip runs one: helper threads started on one shared piece of work, the
//! caller's own part beside them, every helper joined before the caller goes on (CreateThread, then
//! WaitForSingleObject + CloseHandle per helper, in start order).
use crate::Address;

use super::{Handle, WAIT_FOREVER, start};

/// The most helpers `scoped` starts (one `WaitForSingleObject` each; deflate asks for at most 7).
pub const SCOPED_HELPERS_MAX: usize = 63;

/// The shared work as the helpers' entry receives it: a pointer to the caller's `&dyn Fn`.
type Work<'a> = &'a (dyn Fn() + Sync);

/// The helpers' entry: runs the work behind `argument` once.
extern "system" fn scoped_entry(argument: Address) -> u32 {
    // SAFETY: `argument` is the address of `scoped`'s `Work` local, which outlives every helper (joined below).
    let work: &Work<'_> = unsafe { &*(argument.value() as *const Work<'_>) };
    work();
    0
}

/// The started helpers, joined and closed when dropped (also on the way out of a panic, so no helper outlives the
/// borrowed work).
struct Helpers {
    /// The handles of the helpers that started, in start order.
    handles: [Option<Handle>; SCOPED_HELPERS_MAX],
    /// How many started.
    started: usize,
}

impl Drop for Helpers {
    /// C's join: WaitForSingleObject(INFINITE) then CloseHandle, helper by helper in start order.
    fn drop(&mut self) {
        for handle in self.handles[..self.started].iter().flatten() {
            handle.wait(WAIT_FOREVER);
            handle.close();
        }
    }
}

/// C's gzd_gzip pool: up to `helpers` threads (at most SCOPED_HELPERS_MAX; one that fails to start is skipped, as
/// C skips it) each run `work` once with default stack and flags; then the caller runs `beside` and `work` itself;
/// then every helper is joined. `work` shares its job through atomics (C's Interlocked counter); the answer is
/// `beside`'s.
pub fn scoped<R>(helpers: u32, work: &(dyn Fn() + Sync), beside: impl FnOnce() -> R) -> R {
    let shared: Work<'_> = work;
    let argument = Address::new(&shared as *const Work<'_> as usize);
    let mut pool = Helpers { handles: [None; SCOPED_HELPERS_MAX], started: 0 };
    for _ in 0..(helpers as usize).min(SCOPED_HELPERS_MAX) {
        if let Some(handle) = start(0, scoped_entry, argument, 0) {
            pool.handles[pool.started] = Some(handle);
            pool.started += 1;
        }
    }
    let answer = beside();
    work();
    drop(pool);
    answer
}
