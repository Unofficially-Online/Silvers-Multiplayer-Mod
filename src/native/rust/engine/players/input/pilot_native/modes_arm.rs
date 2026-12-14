//! Arming, in 'native' mode (gate.pilot_native) and in stock mode (gate.pilot_stock, gate.pilot_stock_pins): the
//! thread, the CPU and every pin table checked first on the loaded image, X4's functions filled in, then the
//! mode set (UI thread, before the first tick; an identical rerun after a loading-UI reload answers 1).
use x4::CText;

use super::c_api::*;
use super::ids_filter::write_bits;
use super::types::{MODE_NATIVE, MODE_STOCK};
use super::{image_use, pins_verify};

/// pnat_arm_using(requests): 'native' mode with the functions in place (tests set their own); needs the parked
/// pilot and no device sampler.
pub fn arm_using(requests: i32) -> bool {
    if armed() != 0 {
        // identical rerun after a loading-UI reload
        return mode() == MODE_NATIVE && requests == capture_requests();
    }
    if pilot_armed() == 0
        || pilot_suppress() == 0
        || device_armed() != 0
        || base().is_null()
        || !has_refresh()
    {
        return false;
    }
    write_bits();
    set_mode(MODE_NATIVE);
    set_capture_requests(i32::from(requests != 0));
    set_armed(1);
    set_stage(CText::of(c"armed"));
    set_restored(1);
    true
}

/// pstk_arm_refuse(why): why the arming refused, for the probe; always false.
pub fn refuse(why: CText) -> bool {
    write_arm_why(|row| {
        row.append_ctext(why);
    });
    false
}

/// pstk_arm_refuse_pin(table): the pin table that refused and the RVA of its first failing pin; always false.
pub fn refuse_pin(table: CText) -> bool {
    let failed = pin_failed_rva();
    write_arm_why(|row| {
        row.append_ctext(table).append_char(b':').append_hex(failed);
    });
    false
}

/// The stock slots every client may fly: bit s-1 for slots 1..pilot_slot_count (0 for a count out of range).
fn all_slots() -> u32 {
    let count = pilot_slot_count();
    if (1..=PILOT_SLOTS).contains(&count) { (1u32 << count) - 1 } else { 0 }
}

/// This client's own slot is one of `slots`.
fn own_slot_in(slots: u32) -> bool {
    let slot = local_slot();
    slot >= 1 && slot <= pilot_slot_count() && slots.wrapping_shr(slot - 1) & 1 != 0
}

/// pnat_arm_stock_using(capture, slots): stock mode on every client of a wire session with parked controls;
/// slots always hold slot 1; capture on the client whose own slot is a stock slot (X4's own input, no sampler).
pub fn arm_stock_using(capture: i32, slots: u32) -> bool {
    if armed() != 0 {
        if mode() != MODE_STOCK {
            return refuse(CText::of(c"rerun_mode"));
        }
        if i32::from(capture != 0) != stock_capturing() {
            return refuse(CText::of(c"rerun_capture"));
        }
        return slots == stock_slot_mask() || refuse(CText::of(c"rerun_slots"));
    }
    let all = all_slots();
    let mine = own_slot_in(slots);
    if pilot_armed() == 0 {
        return refuse(CText::of(c"pilot_not_armed"));
    }
    if pilot_suppress() == 0 {
        return refuse(CText::of(c"no_suppress"));
    }
    if !source_is_wire() {
        return refuse(CText::of(c"not_wire"));
    }
    if base().is_null() || !has_refresh() || !has_handoff() {
        return refuse(CText::of(c"no_functions"));
    }
    if slots & 1 == 0 {
        return refuse(CText::of(c"slots_without_1"));
    }
    if slots & !all != 0 {
        return refuse(CText::of(c"slots_range"));
    }
    if (capture != 0) != mine {
        return refuse(CText::of(if capture != 0 {
            c"capture_not_a_stock_slot"
        } else {
            c"stock_slot_not_capturing"
        }));
    }
    if capture != 0 && device_armed() != 0 {
        return refuse(CText::of(c"capture_with_device"));
    }
    if slots & !1 != 0 && slots_arm_using(slots) == 0 {
        return false;
    }
    write_bits();
    set_mode(MODE_STOCK);
    set_capture_requests(0);
    stock_arm_reset(capture, slots);
    set_armed(1);
    set_stage(CText::of(c"armed"));
    set_restored(1);
    true
}

/// The arming's first checks on the loaded image: before the first tick, on the UI thread, with a 16-byte
/// compare-and-swap.
fn early_ui_thread_with_cx16() -> Option<CText> {
    if issued() != 0 {
        return Some(CText::of(c"after_first_tick"));
    }
    if x4::os::thread_id() != ui_thread_id() {
        return Some(CText::of(c"thread"));
    }
    if !x4::os::cpu_has_cmpxchg16b() {
        return Some(CText::of(c"cx16"));
    }
    None
}

/// pnat_arm(requests): 'native' mode on the loaded image: thread, CPU and pins checked first, then X4's functions.
pub fn arm(requests: i32) -> bool {
    if armed() == 0 && (early_ui_thread_with_cx16().is_some() || !pins_verify::native_pins()) {
        return false;
    }
    if armed() == 0 {
        image_use::use_image();
    }
    arm_using(requests)
}

/// pnat_stock_pins(slots): every pin table stock piloting needs, the first failure named (each table's answer is
/// cached by its own check: the probe calls this early, before other modules patch X4).
pub fn stock_pins(slots: u32) -> bool {
    if !pins_verify::native_pins() {
        return refuse_pin(CText::of(c"pins_native"));
    }
    if !pins_verify::stock_pins() {
        return refuse_pin(CText::of(c"pins_stock"));
    }
    if slots & !1 == 0 {
        return true;
    }
    if slots_pins() == 0 {
        return refuse_pin(CText::of(c"pins_slots"));
    }
    if construct_pins() == 0 {
        return refuse_pin(CText::of(c"pins_construct"));
    }
    if players_pins() == 0 {
        return refuse_pin(CText::of(c"pins_players"));
    }
    true
}

/// pnat_arm_stock(capture, slots): stock mode on the loaded image.
pub fn arm_stock(capture: i32, slots: u32) -> bool {
    if armed() == 0 {
        if let Some(why) = early_ui_thread_with_cx16() {
            return refuse(why);
        }
        if !stock_pins(slots) {
            return false;
        }
    }
    if armed() == 0 {
        image_use::use_image();
        if slots & !1 != 0 {
            slots_use_image();
        }
    }
    arm_stock_using(capture, slots)
}
