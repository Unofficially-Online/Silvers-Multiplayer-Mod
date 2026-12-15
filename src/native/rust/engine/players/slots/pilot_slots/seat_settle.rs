//! Align the navigation stamp before a parked ship transfers to the player controller.
use x4::Address;
use x4::c::Opaque;
use x4::data::navigation_controller::{REFRESHED_BANK, proposed::REFRESH_TIME};

use super::{c_api, seat};

/// Refresh under the caller's fault guard. A current bank skips the native update, so it can
/// still carry the time of an earlier local view read. The replacement compares double bits.
pub fn settle_at(controller: Address, now: f64, bank: u32, refresh: Option<extern "C" fn(Opaque)>) -> i32 {
    let Some(refresh) = refresh else {
        return 0;
    };
    if controller.is_null() || bank > 1 || !now.is_finite() {
        return 0;
    }
    let cursor = controller.offset(REFRESHED_BANK);
    let before = cursor.load_plain::<u32>();
    refresh(Opaque::of_value(controller.value()));
    if cursor.load_plain::<u32>() != bank {
        return 0;
    }
    let stamp = controller.offset(REFRESH_TIME);
    if before != bank || stamp.load_plain::<u64>() == now.to_bits() {
        return 1;
    }
    stamp.store_plain::<u64>(now.to_bits());
    2
}

/// The initial seat takes a live pose. Preserve the independent late-seat option even on failure.
pub fn start(k: u32) -> bool {
    if c_api::seat_settle() == 0 {
        return seat::seat(k);
    }
    c_api::nav_settle(k);
    let live = c_api::seat_live_pose();
    c_api::seat_live_pose_set(1);
    let ok = seat::seat_live(k);
    c_api::seat_live_pose_set(live);
    ok
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Simulate a controller refresh that leaves the current bank unchanged.
    extern "C" fn already_current(_: Opaque) {}

    /// Check the bank and time guards and preserve the exact bits of the refresh stamp.
    #[test]
    fn restamps_only_an_already_current_bank() {
        let mut controller = [0u64; 32];
        let c = Address::new(controller.as_mut_ptr() as usize);
        let stamp = c.offset(REFRESH_TIME);
        let refresh: Option<extern "C" fn(Opaque)> = Some(already_current);
        assert_eq!(settle_at(c, 4.0, 1, refresh), 0);
        assert_eq!(settle_at(c, f64::NAN, 0, refresh), 0);
        assert_eq!(settle_at(c, 4.0, 2, refresh), 0);
        assert_eq!(settle_at(c, 4.0, 0, None), 0);
        assert_eq!(stamp.load_plain::<u64>(), 0);
        assert_eq!(settle_at(c, -0.0, 0, refresh), 2);
        assert_eq!(stamp.load_plain::<u64>(), (-0.0f64).to_bits());
        assert_eq!(settle_at(c, -0.0, 0, refresh), 1);
    }
}
