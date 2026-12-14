//! Only the frame thread counts a scope. Every exit, including an exception, leaves it again.
use x4::guard;

use super::c_api as c;
use super::types::CACHE;

/// Count nested entries even when they reenter the same scope.
fn within(index: usize, call: impl FnOnce() -> u64) -> u64 {
    if c::thread_id() != c::ui_thread() {
        return call();
    }
    c::enter(index);
    c::count_entry(index);
    guard::finally(call, || c::leave(index))
}

/// Forward a camera or render call to the original selected at entry.
pub fn plain(index: usize, args: c::PlainArgs) -> u64 {
    let next = c::original(index).as_c_fn::<c::Plain>();
    within(index, || args.call(next.expect("scope original")))
}

/// BuildCache takes a floating-point argument in the third position.
pub fn cache(args: c::CacheArgs) -> u64 {
    let next = c::original(CACHE).as_c_fn::<c::BuildCache>();
    within(CACHE, || args.call(next.expect("cache original")))
}
