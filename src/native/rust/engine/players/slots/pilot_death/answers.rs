//! Player interaction events for stories listening on the first player's object.

/// An owned listener hears only its own slot's answer, even if it started listening before ownership.
pub fn own(owner: u32, slot: u32, answer: bool) -> bool {
    answer && owner != 0 && owner == slot
}

/// Shared listeners are delivered separately by the event dispatcher.
#[cfg(test)]
mod tests {
    use super::own;

    /// The exception applies to the answering slot alone and leaves other event kinds alone.
    #[test]
    fn only_the_answering_story() {
        assert!(own(2, 2, true));
        for owner in [0, 1, 3] {
            assert!(!own(owner, 2, true));
        }
        assert!(!own(2, 2, false));
        assert!(!own(0, 0, true));
    }
}
