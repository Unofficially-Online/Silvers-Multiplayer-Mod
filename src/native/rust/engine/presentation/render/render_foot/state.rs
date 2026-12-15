//! The step being replaced, captured before touching the C sample.
use x4::Address;

use super::types::{Item, RawPose, Vector};

/// Retain only the fields consulted by the next step.
pub struct Previous {
    /// The previous figure was usable.
    pub valid: bool,
    /// Previously resolved object.
    pub object: Address,
    /// Previously sampled runtime ID.
    pub id: u64,
    /// Previous step number.
    pub tick: u64,
    /// Previous cached parent.
    pub parent: Address,
    /// Previous raw pose, including padding lanes.
    pub pose: RawPose,
    /// The player's place was usable.
    pub place_ok: bool,
    /// Original player room.
    pub room: Address,
    /// Position and heading in the figure's room.
    pub place: Vector,
    /// Eye height in the same room as the sampled position.
    pub place_y: f64,
    /// Previously estimated lift.
    pub lift: f64,
}

impl Previous {
    /// Snapshot before the interlocked figure ID read, including on a skipped slot.
    pub fn read(item: &Item) -> Self {
        Self {
            valid: item.valid.get() != 0,
            object: item.object.get(),
            id: item.id.get(),
            tick: item.tick.get(),
            parent: item.parent.get(),
            pose: item.pose.get(),
            place_ok: item.place_ok.get() != 0,
            room: item.place_room.get(),
            place: item.place.get(),
            place_y: item.place_y.get(),
            lift: item.lift.get(),
        }
    }
}
