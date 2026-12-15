//! Only this client's player controls its autopilot bar and flight switches. The stop's handover is shared.
use core::ffi::c_char;

use x4::c::Opaque;
use x4::data::input::proposed::{DIRECT_MOUSE_STEERING_ACTIVE, SPACE_FLAG_A};
use x4::data::player::global::ON_HIGHWAY;
use x4::data::player_controller::proposed::function::{AGENT_HAS_AUTHORITY, RELEASE_FLIGHT, TAKE_FLIGHT};
use x4::data::xin_base::proposed::{
    FLIGHT_INPUT_ON, MOUSE_INPUT_SWITCH, MOUSE_STEERING_BLOCKER, MOUSE_STEERING_MODE_A, MOUSE_STEERING_MODE_B,
};
use x4::{Address, Row, gate, image};

use super::state::STATE;
use super::types::PLAYER_SLOTS;
use super::{bar_sites, c_api};

/// An explicit slot scope takes precedence over the local presentation scope.
pub fn own() -> bool {
    if !gate::on_frame_thread() {
        return true;
    }
    let own = c_api::capture_slot().max(1);
    let scope = c_api::scope_slot();
    if (2..=PLAYER_SLOTS).contains(&scope) {
        return scope == own;
    }
    c_api::presentation_open() != 0 || own == 1
}

/// The holder and its controller may both be absent. Use the displacement read from the actual call site.
pub fn bar(holder: Address, displacement: i32, show: bool) {
    if holder.is_null() {
        return;
    }
    let ui = holder.load_plain::<Address>();
    if ui.is_null() {
        return;
    }
    if c_api::bar_installed() != 0 && !own() {
        c_api::bar_kept_add();
        return;
    }
    if show {
        c_api::bar_shown_add();
    } else {
        c_api::bar_hidden_add();
    }
    let table = ui.load_plain::<Address>();
    let entry = table.offset(displacement as usize).load_plain::<Address>();
    let call = entry.as_c_fn::<extern "C" fn(Address)>().expect("autopilot bar");
    call(ui);
}

/// The two switches are restored. Steering changes are observed only.
struct SavedInput {
    /// Flight input on or off.
    flight: u8,
    /// The second flight switch.
    space: u8,
    /// The five steering bytes in C's table order.
    steer: [u8; 5],
}

impl SavedInput {
    /// Read the switch bytes first, on the input object captured before X4's call.
    fn read(input: Address) -> Self {
        Self {
            flight: c_api::input_byte(input, FLIGHT_INPUT_ON),
            space: c_api::input_byte(input, SPACE_FLAG_A),
            steer: core::array::from_fn(|i| c_api::steer_byte(input, i)),
        }
    }

    /// Count the first changed steering byte and leave them all as X4 set them.
    fn restore(self, input: Address) {
        c_api::input_set(input, FLIGHT_INPUT_ON, self.flight);
        c_api::input_set(input, SPACE_FLAG_A, self.space);
        c_api::hold_kept_add();
        if self.steer.into_iter().enumerate().any(|(i, was)| c_api::steer_byte(input, i) != was) {
            c_api::hold_steer_add();
        }
    }
}

/// None releases the input. A take passes the flight byte unchanged, including zero.
pub fn hold(controller: Opaque, flight: Option<u8>) -> u64 {
    let input = c_api::flight_input();
    let other = c_api::hold_installed() != 0 && !input.is_null() && !own();
    let saved = other.then(|| SavedInput::read(input));
    let result = match flight {
        Some(value) => c_api::take_flight(controller, value),
        None => c_api::release_flight(controller),
    };
    if let Some(saved) = saved {
        saved.restore(input);
    } else {
        c_api::hold_own_add();
    }
    result
}

/// The test byte stands in for pilot native's volatile highway flag.
fn highway() -> bool {
    let test = STATE.handover_highway_test.get();
    if test.is_null() {
        image::load_value_in::<u8>(c_api::native_base(), &ON_HIGHWAY) != 0
    } else {
        test.load_plain::<u8>() != 0
    }
}

/// When armed, hand over at an autopilot stop unless X4 already did or the ship is on a highway.
pub fn stop(controller: Opaque) -> u64 {
    let mut flown = c_api::flight_authority(controller);
    if flown == 0 && c_api::handover_on() != 0 && !highway() {
        flown = 1;
        c_api::handover_add();
    }
    hold(controller, Some(flown))
}

/// The handover can only be requested in an active session before the first tick.
pub fn arm() -> bool {
    if !gate::active() || c_api::issued() != 0 {
        return false;
    }
    c_api::handover_enable();
    true
}

/// Format all seven input bytes in the order used by both status rows.
pub fn input_text(out: *mut c_char, capacity: usize) -> i32 {
    let input = c_api::flight_input();
    let mut row = Row::begin_c(out, capacity);
    if input.is_null() {
        row.append_text("-");
    } else {
        let offsets = [
            MOUSE_INPUT_SWITCH,
            MOUSE_STEERING_MODE_A,
            MOUSE_STEERING_MODE_B,
            DIRECT_MOUSE_STEERING_ACTIVE,
            MOUSE_STEERING_BLOCKER,
            FLIGHT_INPUT_ON,
            SPACE_FLAG_A,
        ];
        let bytes = offsets.map(|at| c_api::input_byte(input, at));
        for (i, byte) in bytes.into_iter().enumerate() {
            if i != 0 {
                row.append_text(".");
            }
            row.append_uint(u32::from(byte));
        }
    }
    row.end()
}

/// Bind the three calls to the redirected image before installing release and stop together.
pub fn install_hold() {
    if c_api::hold_installed() != 0 || c_api::page().is_null() {
        return;
    }
    c_api::release_bind(image::address_in(c_api::native_base(), RELEASE_FLIGHT.rva));
    c_api::take_bind(image::address_in(c_api::native_base(), TAKE_FLIGHT.rva));
    c_api::authority_bind(image::address_in(c_api::native_base(), AGENT_HAS_AUTHORITY.rva));
    if c_api::release_install() == 0 {
        return;
    }
    if !bar_sites::hold_stop_install() {
        c_api::release_restore();
        return;
    }
    c_api::hold_installed_set(1);
}

/// Check the release before the stop.
pub fn hold_intact() -> bool {
    c_api::hold_installed() == 0 || (c_api::release_intact() != 0 && c_api::stop_intact() != 0)
}

/// Disable the wrappers first and attempt both restores even if the release was lost.
pub fn restore_hold() -> bool {
    if c_api::hold_installed() == 0 {
        return true;
    }
    c_api::hold_installed_set(0);
    let release = c_api::release_restore() != 0;
    let stop = c_api::stop_restore() != 0;
    if !release || !stop {
        c_api::hold_installed_set(1);
    }
    release && stop
}

/// Both bar sites precede the optional flight hold.
pub fn install() {
    if c_api::bar_pins_ok() == 0 || c_api::bar_installed() != 0 || c_api::page().is_null() {
        return;
    }
    if !show_install() {
        return;
    }
    if !hide_install() {
        c_api::show_restore();
        return;
    }
    c_api::bar_installed_set(1);
    install_hold();
}

/// A hold may still need checking after the bar has been restored.
pub fn intact() -> bool {
    (c_api::bar_installed() == 0 || (c_api::show_intact() != 0 && c_api::hide_intact() != 0)) && hold_intact()
}

/// Restore the hold first. Only a failed bar restore re-enables the bar check.
pub fn restore() -> bool {
    let held = restore_hold();
    if c_api::bar_installed() == 0 {
        return held;
    }
    c_api::bar_installed_set(0);
    let show = c_api::show_restore() != 0;
    let hide = c_api::hide_restore() != 0;
    if !show || !hide {
        c_api::bar_installed_set(1);
    }
    show && hide && held
}

/// The show site: X4's call of the HUD's autopilot on, through our stub.
fn show_install() -> bool {
    let (site, stub, hook) = (c_api::show_site(), c_api::show_stub(), c_api::show_hook());
    bar_sites::bar_site_install(site, stub, hook, c_api::show_disp(), c_api::show_patched())
}

/// The hide site: X4's call of the HUD's autopilot off, through our stub.
fn hide_install() -> bool {
    let (site, stub, hook) = (c_api::hide_site(), c_api::hide_stub(), c_api::hide_hook());
    bar_sites::bar_site_install(site, stub, hook, c_api::hide_disp(), c_api::hide_patched())
}
