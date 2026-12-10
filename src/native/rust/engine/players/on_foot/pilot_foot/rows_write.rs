//! The diagnostic part, read only, at the stock row's end while slot 1 is off its seat or its context is on:
//! foot_bank, foot_fpc, foot_parent and foot_locals. Two clients must print the same bank and controller blocks;
//! a local value that differs names an input of the walk.
use x4::data::{
    camera, component, cutscene_manager, first_person_controller, frame, input, movement_controller,
    platform_api, positional, universe, xin_base,
};
use x4::{Address, Row};

use super::bank_compute::{bank_clear_own, bank_read};
use super::sensitivities_read::sensitivity;
use super::types::DIAG_ROOM;
use super::{at, base, c_api, input_object, read_object, read_pointer};

/// Lower-case hex digits.
const DIGITS: &[u8; 16] = b"0123456789abcdef";

/// `bytes` as hex into `out` with its 0: the digits written, 0 when they do not fit (pfoot_hex).
fn hex(out: &mut [u8], bytes: &[u8]) -> i32 {
    let n = bytes.len();
    if out.len() < 2 * n + 1 {
        return 0;
    }
    for (i, byte) in bytes.iter().enumerate() {
        out[2 * i] = DIGITS[usize::from(byte >> 4)];
        out[2 * i + 1] = DIGITS[usize::from(byte & 15)];
    }
    out[2 * n] = 0;
    (2 * n) as i32
}

/// `n` bytes at `address` (a guarded read); None when any is unreadable.
fn block<const N: usize>(address: Address) -> Option<[u8; N]> {
    let mut bytes = [0u8; N];
    address.read_into(&mut bytes).then_some(bytes)
}

/// The FirstPersonController's three blocks and its seated byte, as one row value.
fn fpc_blocks(row: &mut Row<'_>, fpc: Address) {
    let a = block::<0x40>(fpc.offset(movement_controller::POSE));
    let b = a.and_then(|_| block::<0x60>(fpc.offset(first_person_controller::READY)));
    let c = b.and_then(|_| block::<0xa0>(fpc.offset(movement_controller::proposed::TRANSFORM_COPY)));
    let d = c.and_then(|_| fpc.offset(first_person_controller::SEATED).read::<u8>());
    let (Some(a), Some(b), Some(c), Some(d)) = (a, b, c, d) else {
        row.text("foot_fpc", "unreadable");
        return;
    };
    row.key("foot_fpc");
    row.write_part(|out| hex(out, &a));
    row.append_char(b'/');
    row.write_part(|out| hex(out, &b));
    row.append_char(b'/');
    row.write_part(|out| hex(out, &c));
    row.append_text("/");
    row.append_hex_digits(u32::from(d), 2);
}

/// "1"/"0" for a value read, "?" when not.
fn known(ok: bool, on: bool) -> &'static str {
    if !ok {
        "?"
    } else if on {
        "1"
    } else {
        "0"
    }
}

/// The diagnostic part into `out` (pfoot_diag): its status_end, 0 without the image or room.
pub fn diag(out: &mut [u8]) -> i32 {
    if base().is_null() || out.len() < DIAG_ROOM {
        return 0;
    }
    let Some(mut bank) = bank_read() else { return 0 };
    bank_clear_own(&mut bank);
    let mut row = Row::continue_at(out);
    row.key("foot_bank");
    row.write_part(|part| hex(part, &bank));
    let universe_object = read_pointer(at(universe::global::INSTANCE.rva)).unwrap_or(Address::new(0));
    let player_object = if universe_object.is_null() {
        None
    } else {
        read_object(universe_object.offset(universe::PLAYER.offset))
    };
    let fpc = player_object
        .and_then(|player_object| read_object(player_object.offset(positional::MOVEMENT_CONTROLLER)));
    let is_fpc = fpc
        .and_then(read_pointer)
        .is_some_and(|vtable| vtable == at(first_person_controller::global::VTABLE.rva));
    match fpc {
        Some(fpc) if is_fpc => fpc_blocks(&mut row, fpc),
        _ => {
            row.text("foot_fpc", "-");
        }
    }
    let mut class = c_api::WORLD_NONE;
    let mut key = 0u64;
    if let Some(parent) =
        player_object.and_then(|player_object| read_object(player_object.offset(component::PARENT.offset)))
        && let Some(parent_id) = parent.offset(component::RUNTIME_ID.offset).read::<u64>()
    {
        key = c_api::world_key(parent_id, &mut class);
    }
    row.key("foot_parent");
    row.append_hex64(key);
    row.append_text("/");
    row.append_uint(class);
    locals(&mut row, universe_object);
    row.end()
}

/// The client-local values of the walk: external view, cutscene, the four device values, the sensitivities and
/// the view bank (foot_locals).
fn locals(row: &mut Row<'_>, universe_object: Address) {
    let input_of = input_object();
    let mode = if universe_object.is_null() {
        None
    } else {
        read_object(universe_object.offset(universe::proposed::PLAYER_CAMERA))
            .and_then(|camera_object| camera_object.offset(camera::MODE).read::<u32>())
    };
    let cut = read_pointer(at(cutscene_manager::global::INSTANCE.rva)).and_then(|manager| {
        if manager.is_null() {
            Some(Address::new(0))
        } else {
            read_pointer(manager.offset(cutscene_manager::CAMERA))
        }
    });
    let device = input_of.and_then(|input_of| {
        let on = input_of.offset(xin_base::proposed::MOUSE_INPUT_SWITCH).read::<u8>()?;
        let device = read_pointer(input_of.offset(input::proposed::DEVICE))?;
        Some((on, device))
    });
    let flag = read_pointer(at(frame::global::OBJECT.rva))
        .and_then(|flag_at| if flag_at.is_null() { Some(0) } else { flag_at.read::<u8>() });
    let inner = read_pointer(at(input::global::LOOK_HOLDER.rva)).and_then(|holder| {
        if holder.is_null() {
            return Some(0);
        }
        let platform = read_pointer(holder.offset(platform_api::proposed::PLATFORM.offset))?;
        if platform.is_null() { Some(0) } else { platform.offset(input::proposed::LOOK_HELD).read::<u8>() }
    });
    let view = at(component::global::VIEW_CACHE_LATEST_INDEX.rva).read::<u32>();
    let yaw = input_of.and_then(|input_of| sensitivity(input_of, input::proposed::RANGE_FP_YAW as i32));
    let pitch = input_of.and_then(|input_of| sensitivity(input_of, input::proposed::RANGE_FP_PITCH as i32));
    row.key("foot_locals");
    row.append_text("ext:");
    row.append_text(known(mode.is_some(), mode.is_some_and(|mode| mode != 0)));
    row.append_text("/cut:");
    row.append_text(known(cut.is_some(), cut.is_some_and(|cut| !cut.is_null())));
    row.append_text("/dev:");
    match (device, flag, inner) {
        (Some((on, device)), Some(flag), Some(inner)) => {
            row.append_int(i32::from(on != 0));
            row.append_text(",");
            row.append_int(i32::from(!device.is_null()));
            row.append_text(",");
            row.append_int(i32::from(flag != 0));
            row.append_text(",");
            row.append_int(i32::from(inner != 0));
        }
        _ => {
            row.append_text("?");
        }
    }
    row.append_text("/sens:");
    sensitivity_text(row, yaw);
    row.append_text(",");
    sensitivity_text(row, pitch);
    row.append_text("/view:");
    row.append_text(known(view.is_some(), view.is_some_and(|view| view != 0)));
}

/// A sensitivity as C's "%.9g" of the float, "-" when unset.
fn sensitivity_text(row: &mut Row<'_>, value: Option<f32>) {
    match value {
        Some(value) => {
            row.format_f64(c"%.9g", f64::from(value));
        }
        None => {
            row.append_text("-");
        }
    }
}
