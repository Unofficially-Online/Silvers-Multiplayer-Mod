//! A new UI thread must start counting outside every tracked scope.
use super::c_api as c;
use super::types::{HOOKS, TOP_FRAMES};
use super::x4_needs::{in_image, returned_from};

/// Accept the stack only when it reaches the system and no return address belongs to a scope.
pub fn frame_top() {
    let me = c::thread_id();
    if c::installed.get() == 0 || c::ready.get() == me || me != c::ui_thread() {
        return;
    }
    c::ready.set(0);
    if (0..HOOKS).any(|i| c::depth(i) != 0) {
        return;
    }

    let (frames, count) = c::capture();
    c::top_tries.set(c::top_tries.get().wrapping_add(1));
    if !(1..TOP_FRAMES).contains(&count) || in_image(frames[count - 1]) {
        return;
    }
    for &frame in &frames[..count] {
        if (0..HOOKS).any(|i| returned_from(i, frame)) {
            return;
        }
    }
    c::ready.set(me);
    c::stage(x4::CText::of(c"ready"));
}
