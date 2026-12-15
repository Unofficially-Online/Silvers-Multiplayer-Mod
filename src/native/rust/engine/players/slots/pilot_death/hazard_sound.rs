//! The 2D hazard warning plays on the moving player's client. Its timer and random draw stay in sync.

/// A sound with no known player, or one outside a session, retains the original behaviour.
pub fn local(owner: u32, slot: u32, active: bool) -> bool {
    owner == 0 || !active || owner == slot
}

/// The routing decision is independent of the position of either player.
#[cfg(test)]
mod tests {
    use super::local;

    /// Single listener per known player. Unowned and offline calls pass through.
    #[test]
    fn one_client_hears_each_warning() {
        for slot in [1, 2, 3, 8] {
            for owner in [1, 2, 3, 8] {
                assert_eq!(local(owner, slot, true), slot == owner);
                assert!(local(owner, slot, false));
            }
            assert!(local(0, slot, true));
        }
    }
}
