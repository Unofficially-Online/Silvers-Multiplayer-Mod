//! Scope the guest's fast travel menu to the client replaying its own key.
use x4::data::player::proposed::{self as player, function, pin};

/// The seating paths and calls strictly inside the pinned undock handler run on every client.
pub fn simulation(ret: usize) -> bool {
    let undock = pin::HANDLE_ACTION_WHOLE;
    (function::SEAT_HELPER.rva as usize..player::SEAT_HELPER_END as usize).contains(&ret)
        || (function::ENTER_CONTROL_POSITION.rva as usize..player::SEAT_END as usize).contains(&ret)
        || ret == player::DOCKED_SEAT_MENU_RETURN as usize
        || (ret > undock.rva as usize && ret < (undock.rva + undock.size) as usize)
}

/// The two endpoints must stay outside the handler.
#[cfg(test)]
mod tests {
    use super::*;

    /// Test the first and last possible return sites and the adjacent addresses.
    #[test]
    fn undock_return_addresses_exclude_both_ends() {
        let key = pin::HANDLE_ACTION_WHOLE;
        let start = key.rva as usize;
        let end = start + key.size as usize;
        assert!(!simulation(start) && !simulation(end));
        assert!(simulation(start + 1) && simulation(end - 1));
        assert!(simulation(player::DOCKED_SEAT_MENU_RETURN as usize));
    }
}
