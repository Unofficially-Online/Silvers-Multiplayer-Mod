//! Cache the local ship and both poses, including a failed lookup, for the rest of the tick.
use x4::Address;

use super::types::{PILOTS, Pose};
use super::{access_read, c_api};

/// A value snapshot for the local evaluation. No reference into the cache crosses a cast.
pub struct View {
    /// Ship in the current slot.
    pub own: Address,
    /// Simulation pose and velocity.
    pub body: [f32; 24],
    /// Display of the immediately preceding tick, when prediction was active.
    pub display: Option<Pose>,
}

/// Refresh the cache once and set its valid flag last.
fn refresh(tick: u64) {
    c_api::clear_owner();
    c_api::owner().tick.set(tick);
    let local = c_api::local_slot();
    if local == 0
        || local > c_api::slot_count()
        || c_api::resolved(local - 1) == 0
        || c_api::present(local, tick) == 0
    {
        return;
    }
    let i = local - 1;
    c_api::owner().own.set(c_api::slot_object(i));
    if !access_read::cache_bank(c_api::owner().own.get()) {
        return;
    }
    if c_api::predict_armed() != 0
        && local <= PILOTS
        && c_api::prediction(i) != 0
        && c_api::display_tick(i).wrapping_add(1) == tick
    {
        let mut pose = Pose::default();
        c_api::read_display(i, &mut pose);
        c_api::owner().display.set(pose);
        c_api::owner().moved.set(1);
    }
    c_api::owner().valid.set(1);
}

/// Obtain this tick's cached ship and previous display only if a full bank was read.
pub fn view(tick: u64) -> Option<View> {
    if c_api::owner().tick.get() != tick {
        refresh(tick);
    }
    let owner = c_api::owner();
    (owner.valid.get() != 0).then(|| View {
        own: owner.own.get(),
        body: owner.body.get(),
        display: (owner.moved.get() != 0).then(|| owner.display.get()),
    })
}
