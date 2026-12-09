//! A control's place in the stock replay's lists of ranges or states.

/// The index of `id` in the first `count` of `list`, -1 when absent (opred_index).
pub fn index(list: &[u16], id: u32) -> i32 {
    list.iter().position(|&entry| u32::from(entry) == id).map_or(-1, |i| i32::try_from(i).unwrap_or(-1))
}
