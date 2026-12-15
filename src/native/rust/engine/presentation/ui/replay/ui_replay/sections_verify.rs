//! The section's rules: each event by its op and family, the whole section byte for byte (C's ui_replay/section.h).
use x4::CText;

use super::activities_capture;
use super::c_api::{self, Why};
use super::types::{
    EVENT_MAX, EVENTS_MAX, HEAD, HOOKS, INVENTORY_KINDS, LUA_GLOBALS, OFFSET, REF, SECTION_MAX,
};
use super::types::{VERSION, family, op};

/// Whether the armed families hold `bits`.
fn armed(bits: u32) -> bool {
    c_api::families() & bits != 0
}

/// Whether event `code` of `slot` with `data` follows its family's rule; else `why` names the rule (C's
/// uirep_event_ok). The other families answer for their own ops and write `why` themselves.
pub fn event_ok(slot: u32, code: u32, data: &[u8], why: Why) -> bool {
    let n = data.len();
    let refuse = |reason: &'static core::ffi::CStr| {
        why.set(CText::of(reason));
        false
    };
    match code {
        op::ACTIVITY_START | op::ACTIVITY_STOP => {
            if !armed(family::TRAVEL)
                || n != 2
                || data[1] > 1
                || !activities_capture::activity_valid(slot, i32::from(data[0]), code == op::ACTIVITY_STOP)
            {
                return refuse(c"ui_activity");
            }
            true
        }
        op::TARGET_SET => {
            if !armed(family::TARGET) || n != REF + 1 + OFFSET || data[REF] > 1 {
                return refuse(c"ui_target");
            }
            true
        }
        op::TARGET_CLEAR => {
            if !armed(family::TARGET) || n != REF {
                return refuse(c"ui_target");
            }
            true
        }
        op::ORDERS_CLEAR => {
            if !armed(family::ORDERS) || n != REF {
                return refuse(c"ui_orders");
            }
            true
        }
        op::ORDERS_CLEAR2 => {
            if !armed(family::ORDERS) || n != REF + 1 || data[REF] > 3 {
                return refuse(c"ui_orders");
            }
            true
        }
        op::LUA_CALL => {
            if !armed(family::ORDERS) || n == 0 {
                return refuse(c"ui_orders");
            }
            true
        }
        op::QUEUE => {
            if !armed(family::QUEUE) || n == 0 || c_api::queue_length(data) as usize != n {
                return refuse(c"ui_queue");
            }
            true
        }
        op::QUEUE_PARAM | op::QUEUE_LIST => {
            if !armed(family::QUEUE) || n == 0 {
                return refuse(c"ui_queue");
            }
            true
        }
        op::LUA_GLOBAL => {
            // slot 1 only (MD's player.entity is slot 1's player), or every slot with missions per player
            if !armed(family::EVENTS)
                || (slot != 1 && !c_api::mpp_armed())
                || n < 2
                || data[0] == 0
                || data[0] > LUA_GLOBALS
            {
                return refuse(c"ui_events");
            }
            true
        }
        op::PLAN_EVENT => {
            if !armed(family::EVENTS) || (slot != 1 && !c_api::mpp_armed()) || !plan_event(data) {
                return refuse(c"ui_plan_event");
            }
            true
        }
        op::COMPSLOT => c_api::compslot_event_ok(slot, code, data, why),
        op::TRADE_LUA | op::TRADE_FFI => c_api::trade_event_ok(slot, code, data, why),
        op::INVENTORY_CLICK => {
            if !armed(family::INVENTORY)
                || (slot != 1 && !c_api::mpp_armed())
                || n < 2
                || !inventory_kind(data[0])
            {
                return refuse(c"ui_inventory");
            }
            true
        }
        op::CALL => {
            // the call hook's spec, its family armed, and its arguments exactly
            let hook = data.first().map(|&h| u32::from(h)).filter(|&h| h < HOOKS);
            let known = hook.filter(|&h| c_api::spec_known(h));
            match known {
                Some(h) if armed(c_api::hook_family(h)) && c_api::call_length(h, data) as usize == n => true,
                _ => refuse(c"ui_call"),
            }
        }
        op::BUILD_PART => c_api::build_event_ok(slot, code, data, why),
        // presentation/ui/menus/ui_bulk
        op::BULK_PART => c_api::bulk_event_ok(slot, data, why),
        op::FACTION_PART => c_api::faction_event_ok(slot, code, data, why),
        op::MISSION | op::CONVERSATION => c_api::missions_event_ok(slot, code, data, why),
        _ => refuse(c"ui_op"),
    }
}

/// Whether a whole section `bytes` of `slot` is as the wire carries it, every byte accounted for; its capture tick's
/// low 16 bits, else `why` (C's uirep_section_ok).
pub fn section_ok(slot: u32, bytes: &[u8], why: Why) -> Option<u16> {
    let n = bytes.len();
    let refuse = || {
        why.set(CText::of(c"ui_section"));
        None
    };
    if !(HEAD + 2..=SECTION_MAX).contains(&n) || bytes[0] != VERSION {
        return refuse();
    }
    let count = usize::from(bytes[3]);
    if count == 0 || count > EVENTS_MAX {
        return refuse();
    }
    let mut at = HEAD;
    for _ in 0..count {
        if n - at < 2 {
            return refuse();
        }
        let (code, length) = (u32::from(bytes[at]), usize::from(bytes[at + 1]));
        at += 2;
        if length > n - at || length > EVENT_MAX {
            return refuse();
        }
        if !event_ok(slot, code, &bytes[at..at + length], why) {
            return None;
        }
        at += length;
    }
    if at != n {
        return refuse();
    }
    Some(u16::from_le_bytes([bytes[1], bytes[2]]))
}

/// The first byte of a recorded inventory click identifies a nonzero Lua codec.
fn inventory_kind(kind: u8) -> bool {
    (1..=INVENTORY_KINDS).contains(&kind)
}

#[cfg(test)]
mod tests {
    use super::{INVENTORY_KINDS, inventory_kind};

    /// Checks the alert and pilot assignment inventory codes and both invalid bounds.
    #[test]
    fn alerts_and_pilot_assignments_are_valid_inventory_clicks() {
        assert!(inventory_kind(12));
        assert!(inventory_kind(13));
        assert!(!inventory_kind(0));
        assert!(!inventory_kind(INVENTORY_KINDS + 1));
    }
}

/// Counted screen and control strings, then the optional macro's tag and counted name.
/// Screen is mandatory. The macro name is present exactly when the tag is one.
fn plan_event(data: &[u8]) -> bool {
    let Some((screen, rest)) = plan_text(data, 48) else {
        return false;
    };
    let Some((_, rest)) = plan_text(rest, 48) else {
        return false;
    };
    let Some((&kind, rest)) = rest.split_first() else {
        return false;
    };
    let Some((name, tail)) = plan_text(rest, 60) else {
        return false;
    };
    !screen.is_empty() && kind == u8::from(!name.is_empty()) && tail.is_empty()
}

/// Split one length-prefixed printable ASCII field without reading beyond the supplied event.
fn plan_text(data: &[u8], max: usize) -> Option<(&[u8], &[u8])> {
    let (&len, rest) = data.split_first()?;
    let (text, tail) = rest.split_at_checked(usize::from(len))?;
    if text.len() > max || !text.iter().all(|b| (b' '..=b'~').contains(b)) {
        return None;
    }
    Some((text, tail))
}

/// Wire format for construction map actions.
#[cfg(test)]
mod plan_tests {
    use super::plan_event;

    /// Reject truncated fields, invalid flags, malformed names and surplus bytes.
    #[test]
    fn screen_control_and_macro_are_bounded_and_unambiguous() {
        assert!(plan_event(b"\x01A\0\0\0"));
        let named = b"\x01A\x01B\x01\x01M";
        assert!(plan_event(named));
        for n in 0..named.len() {
            assert!(!plan_event(&named[..n]));
        }
        assert!(!plan_event(b"\0\0\0\0"));
        assert!(!plan_event(b"\x01A\0\x01\0"));
        assert!(!plan_event(b"\x01A\0\0\x01M"));
        assert!(!plan_event(b"\x01A\0\x02\x01M"));
        assert!(!plan_event(b"\x01A\0\0\0x"));
        assert!(!plan_event(b"\x01A\0\x01\x01\x7f"));
        let mut full = [b'a'; 160];
        full[0] = 48;
        full[49] = 48;
        full[98] = 1;
        full[99] = 60;
        assert!(plan_event(&full));
        full[0] = 49;
        assert!(!plan_event(&full));
    }
}
