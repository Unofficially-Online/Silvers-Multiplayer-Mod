//! Let cutscene and monitor cameras follow the objects they are mounted on.
use x4::Address;

use super::attachments_follow::{self as attachments, Bank, Link, Plan};
use super::c_api::Attachment;
use super::state::bump;
use super::types::OTHERS;
use super::{c_api as c, x4_needs as x};

/// The player may be absent even when reading the camera list succeeds.
struct Cameras {
    /// Published view bank for this pass.
    index: u32,
    /// Owner of the inline camera list.
    universe: Address,
    /// Player camera to skip, possibly null.
    player: Address,
    /// Checked number of entries in the list.
    count: usize,
}

/// Read the published bank before following the universe's camera pointers.
fn cameras() -> Option<Cameras> {
    let index = attachments::published()?;
    let universe = c::non_null(x::universe())?;
    let player = c::pointer(universe.offset(x::PLAYER))?;
    let count = c::word(universe.offset(x::CAMERA_COUNT))? as usize;
    (count <= x::CAMERAS_MAX).then_some(Cameras { index, universe, player, count })
}

/// Stop at the first displaced member, even if it has changed parents.
fn displaced(bank: &Bank) -> Option<Link> {
    let entries = bank.entries();
    for first in 1..bank.table.count as usize - 1 {
        let key = entries.key(first);
        if key.is_null() {
            continue;
        }
        let Some(shown) = c::drawn(key, bank.index) else {
            continue;
        };
        if !bank.parent_matches(first) {
            bump(&c::oth_parent);
            return None;
        }
        return Some(Link { first, shown });
    }
    None
}

/// Compute the motion only when all poses and the original parent are usable.
fn plan(bank: &Bank, link: &Link) -> Option<Plan> {
    let finite = bank.finite();
    let transforms = bank.transforms(link);
    if !finite {
        return None;
    }
    let (next, delta) = transforms.motion()?;
    Plan::new(bank, link.first, next, delta)
}

/// Snapshot one non-player camera and attempt to follow its displaced parent.
fn visit(camera: Address, bank: u32, render: bool) -> bool {
    bump(&c::oth_cameras);
    let table = c::other_table(camera, bank);
    let Some(bank) = table.and_then(|table| Bank::read(table, bank)) else {
        bump(&c::oth_table);
        return true;
    };
    let Some(link) = displaced(&bank) else {
        return true;
    };
    if c::other_open.get() >= OTHERS {
        bump(&c::oth_full);
        return false;
    }
    let Some(plan) = plan(&bank, &link) else {
        bump(&c::oth_table);
        return true;
    };
    let target = Attachment::other(c::other_open.get(), &bank.table, link.first);
    bank.install(target, &plan, render);
    c::other_open.set(c::other_open.get().wrapping_add(1));
    bump(&c::oth_written);
    true
}

/// A full restore list stops the walk only when another camera would need a slot.
pub fn enter() -> bool {
    c::other_open.set(0);
    if c::base().is_null() || ((c::open() == 0 || c::swap_count.get() == 0) && c::predictor_open() == 0) {
        return false;
    }
    let Some(list) = cameras() else {
        bump(&c::oth_table);
        return false;
    };
    let render = c::frame_open() != 0;
    for i in 0..list.count {
        let Some(camera) = c::non_null(x::camera_at(list.universe, i)) else {
            continue;
        };
        if camera != list.player && !visit(camera, list.index, render) {
            break;
        }
    }
    c::other_open.get() != 0
}

/// Release the last camera first, preserving any new bank the engine installed.
pub fn leave(entered: bool) {
    if !entered {
        return;
    }
    for index in (0..c::other_open.get()).rev() {
        let target = Attachment::Other(index);
        if !attachments::restore(target) {
            bump(&c::oth_foreign);
            continue;
        }
        bump(&c::oth_restored);
        if c::other_eye_open(index) != 0 {
            target.restore_eye();
            bump(&c::oth_eye);
        }
    }
    c::other_open.set(0);
}
