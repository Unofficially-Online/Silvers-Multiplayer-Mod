//! A hooked export by its name (ux_find), for the marks.
use super::state::STATE;

/// The index of the hooked export named `name` (C compares strlen and the bytes), None when none is.
pub fn find(name: &[u8]) -> Option<u32> {
    (0..STATE.count.get()).find(|&i| {
        let hooked = STATE.name.at(i as usize).bytes().expect("ux_name");
        hooked == name
    })
}
