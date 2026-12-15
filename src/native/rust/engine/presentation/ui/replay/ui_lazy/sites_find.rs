//! Classify every image frame below the first Lua frame, even past the recorded six.
use super::x4_needs::DISPLAY_RANGES;

/// A frame inside a map or radar presentation routine. The upper bound is exclusive.
pub fn display(rva: u32) -> bool {
    DISPLAY_RANGES.iter().any(|&(start, size)| rva.wrapping_sub(start) < size)
}

/// Frame classification independent of the native stack walk.
#[cfg(test)]
mod tests {
    use super::*;

    /// Every extent includes its first and last byte, and neither neighbour.
    #[test]
    fn exact_extents_only() {
        for (start, size) in DISPLAY_RANGES {
            assert!(!display(start - 1));
            assert!(display(start));
            assert!(display(start + size - 1));
            assert!(!display(start + size));
        }
        assert!(!display(0));
        assert!(!display(u32::MAX));
    }
}
