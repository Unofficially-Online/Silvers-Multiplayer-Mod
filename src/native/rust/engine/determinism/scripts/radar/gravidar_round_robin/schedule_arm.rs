//! The UI arms before load. The main thread zeros the cursor and may hold the first pass.
use x4::data::gravidar;
use x4::gate;

use super::c_api as c;
use super::cursor_read::sample;
use super::state::{add, stage};
use super::types::{CURSOR, HOLD, Mode, ORDER, Unavailable};
use super::worker_bind::bind;
use super::x4_needs::{pins, ready_lock};

/// A configuration reload may repeat exactly the active mask.
pub fn arm(mask: u32) -> bool {
    if c::armed() != 0 {
        return gate::active() && c::schedule_mask.get() == mask;
    }
    if mask & CURSOR == 0
        || mask > (CURSOR | HOLD | ORDER)
        || !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || gate::tick() != 0
        || !gate::on_frame_thread()
        || c::path_ready() == 0
        || c::time_sync_ready() == 0
        || (mask & ORDER != 0 && c::world_installed() == 0)
        || !pins()
    {
        return false;
    }
    c::schedule_mask.set(mask);
    c::publish_armed();
    true
}

/// Only actual writes count, and the last nonzero cursor survives later reads.
fn note_write(prior: u64) {
    if prior != 0 {
        c::boot_prior.set(prior);
        add(&c::boot_writes, 1);
    }
}

/// A busy pass leaves the boot check pending for the next tick.
fn busy() -> bool {
    add(&c::boot_busy, 1);
    true
}

/// An already enabled worker falls through to the ordinary boot observation.
fn try_hold(phase: i32) -> Option<bool> {
    match sample(Mode::HoldDisabled) {
        Err(Unavailable::Unreadable) => Some(stage(c"hold_read", false)),
        Err(Unavailable::Busy) => Some(busy()),
        Ok(now) if now.enabled == 0 => {
            note_write(now.prior);
            c::held.set(1);
            c::zeroed.set(1);
            c::hold_phase.set(phase as u64);
            Some(stage(c"boot_hold", true))
        }
        Ok(_) => {
            add(&c::hold_enabled, 1);
            None
        }
    }
}

/// The menu can reset only a disabled worker. During load a later nonzero cursor latches the pass.
pub fn boot(phase: i32) -> bool {
    if c::armed() == 0 || c::latched.get() != 0 || c::admitted.get() != 0 || c::held.get() != 0 {
        return true;
    }
    if !bind() {
        return false;
    }
    add(&c::boot_checks, 1);
    if phase != 0
        && c::schedule_mask.get() & HOLD != 0
        && let Some(done) = try_hold(phase)
    {
        return done;
    }
    let mode = if phase == 0 {
        Mode::ZeroDisabled
    } else if c::zeroed.get() != 0 {
        Mode::Read
    } else {
        Mode::Zero
    };
    let now = match sample(mode) {
        Ok(now) => now,
        Err(Unavailable::Busy) => return busy(),
        Err(Unavailable::Unreadable) => return stage(c"boot_read", false),
    };
    note_write(now.prior);
    if phase == 0 {
        c::zeroed.set(i32::from(now.enabled == 0));
        return stage(if now.enabled != 0 { c"boot_menu" } else { c"boot_zero" }, true);
    }
    if c::zeroed.get() != 0 && now.cursor != 0 {
        c::latched.set(1);
        c::boot_cursor.set(now.cursor);
        c::boot_count.set(now.count);
        return stage(c"boot_pass", true);
    }
    c::zeroed.set(1);
    stage(c"boot_zero", true)
}

/// Release the busy byte even if validating the held slot fails.
pub fn release() -> bool {
    if c::armed() == 0 || c::schedule_mask.get() & HOLD == 0 {
        return true;
    }
    if c::held.get() == 0 {
        return stage(if c::hold_enabled.get() != 0 { c"hold_enabled" } else { c"hold_missed" }, false);
    }
    if !bind() {
        return false;
    }
    let worker = c::worker();
    let mut enabled = 0u32;
    let ok = ready_lock(worker).plain(|| {
        let ready = worker.offset(gravidar::IDLE);
        if ready.load_plain::<u8>() != 0 {
            return false;
        }
        let valid = c::slot().read::<u64>().is_some_and(|cursor| {
            worker.offset(gravidar::ENABLED).read_slice(core::slice::from_mut(&mut enabled))
                && enabled == 1
                && cursor == 0
        });
        ready.store_plain(1u8);
        c::held.set(0);
        c::released.set(1);
        valid
    });
    if c::released.get() == 0 {
        return stage(c"hold_lost", false);
    }
    ok || stage(if enabled != 1 { c"hold_no_init" } else { c"hold_pass" }, false)
}
