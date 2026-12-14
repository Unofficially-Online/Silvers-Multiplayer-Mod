//! Stop precedence and the short piloting report used after normal status updates end.
use x4::{CText, Row};

use super::c_api as c;
use super::status_write;
use super::types::SLOTS;

/// Native pilot stop code.
pub const NATIVE_STOP: u32 = 113;
/// Default stop for stock input replay.
pub const STOCK_STOP: u32 = 155;
/// Stop code for pedestrian input.
pub const FOOT_STOP: u32 = 185;

/// The most specific failed stock subsystem takes priority over the parent stop.
pub fn reason() -> u32 {
    if c::native_failed() == 0 {
        91
    } else if c::stock_mode() == 0 {
        NATIVE_STOP
    } else if c::replay_failed() != 0 {
        164
    } else if c::chair_failed() != 0 {
        226
    } else if c::helm_failed() != 0 {
        225
    } else if c::tele_failed() != 0 {
        222
    } else if c::foot_failed() != 0 {
        FOOT_STOP
    } else if c::present_failed() != 0 {
        162
    } else if c::slots_failed() != 0 {
        161
    } else if c::death_failed() != 0 {
        163
    } else {
        STOCK_STOP
    }
}

/// Only a null pointer substitutes a dash for a stage, even when its string is empty.
fn stage(text: CText) -> CText {
    if text.is_null() { CText::of(c"-") } else { text }
}

/// Include the individual walking flags of participating guests after the foot modules.
fn walking(row: &mut Row<'_>) {
    if row.fits() && c::foot_armed() != 0 {
        row.append_text(" foot=").append_ctext(c::foot_stage());
        row.append_text(" foot_why=").append_ctext(c::foot_why());
        row.append_text(" foot_state=").append_uint(c::foot_state());
        row.append_text(" foot_entries=").append_uint(c::foot_entries());
        row.append_text("/").append_i64(c::foot_late());
    }
    if row.fits() && c::bodies_armed() != 0 {
        row.append_text(" bodies=").append_ctext(c::bodies_stage());
        row.append_text(" bodies_why=").append_ctext(c::bodies_why());
        row.append_text(" bodies_mask=").append_hex(c::bodies_mask());
    }
    if row.fits() && c::foot_slots_armed() != 0 {
        row.append_text(" foot_slots=").append_ctext(c::foot_slots_stage());
        row.append_text(" foot_slots_why=").append_ctext(c::foot_slots_why());
        for slot in 2..=SLOTS {
            if !row.fits() {
                break;
            }
            if c::slots_mask() >> (slot - 1) & 1 != 0 {
                row.append_text(" fs").append_uint(slot);
                row.append_text("=").append_int(c::walking(slot));
            }
        }
    }
}

/// The refusal suffix may be empty, with a negative return reserved for failure.
fn slots(row: &mut Row<'_>) {
    if row.fits() && c::tele_armed() != 0 {
        row.append_text(" teleport=").append_ctext(c::tele_stage());
        row.append_text(" teleport_why=").append_ctext(c::tele_why());
        row.append_text(" teleport_slot=").append_uint(c::failed_slot());
    }
    if row.fits() && c::slots_armed() != 0 {
        row.append_text(" slots=").append_ctext(c::slots_stage());
        row.append_text(" slots_why=").append_ctext(c::slots_why());
        row.append_text(" leave=").append_ctext(stage(c::leave_last()));
    }
    if row.fits() && c::slots_armed() != 0 {
        row.write_part(c::refusal_row);
    }
    if row.fits() && c::death_armed() != 0 {
        row.append_text(" death=").append_ctext(c::death_stage());
        row.append_text(" death_why=").append_ctext(c::death_why());
    }
}

/// Presentation, sound and replay append only their armed stages.
fn presentation(row: &mut Row<'_>) {
    if row.fits() && c::present_armed() != 0 {
        row.append_text(" present=").append_ctext(c::present_stage());
        row.append_text(" present_why=").append_ctext(c::present_why());
    }
    if row.fits() && c::sound_armed() != 0 {
        row.append_text(" sound_context=").append_ctext(c::sound_why());
    }
    if row.fits() && c::replay_armed() != 0 {
        row.append_text(" replay=").append_ctext(c::replay_stage());
        row.append_text(" replay_why=").append_ctext(c::replay_why());
    }
}

/// Leave the caller's buffer untouched when no piloting window was armed.
pub fn write(row: &mut Row<'_>) {
    if c::armed.get() == 0 {
        return;
    }
    row.append_text("reason=").append_uint(reason());
    row.append_text(" pilot=").append_ctext(stage(c::stage_text()));
    row.append_text(" native=").append_ctext(stage(c::native_stage()));
    row.append_text(" fail=").append_ctext(stage(c::native_fail_stage()));
    let why = if c::has_arm_why() != 0 { c::arm_why() } else { CText::of(c"-") };
    row.append_text(" arm_why=").append_ctext(why);
    if row.fits() && c::has_changes() != 0 {
        row.append_text(" changed=").append_ctext(c::changes());
    }
    walking(row);
    slots(row);
    presentation(row);
    status_write::join(row, true);
}
