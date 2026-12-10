//! Setting and resetting the cockpit tint as X4's SetCockpitTintAction does, for this client's own slot.
use core::sync::atomic::Ordering::SeqCst;

use x4::guard::{self, Filter};
use x4::{Address, CText, image};

use super::c_api::{self, SLOTS};
use super::pins_verify::pins;
use super::state::STATE;
use super::types::{MODE_ARGB, MODES, RESET};
use x4::data;

/// This client's own slot (the test hook's answer when a test set one).
fn own_slot() -> i32 {
    match STATE.own_slot_test.get() {
        Some(own_slot_test) => own_slot_test(),
        None => c_api::own_slot().cast_signed(),
    }
}

/// X4's UI controller (owner of the HUD colours) via GameClient's cell; NULL when a link is missing or unreadable.
fn ui_controller() -> Address {
    let Some(game_client) = image::read_global::<Address>(&data::game_client::global::INSTANCE) else {
        return Address::NULL;
    };
    if game_client.is_null() {
        return Address::NULL;
    }
    let Some(cell) = game_client.offset(data::game_client::UI_CONTROLLER_CELL).read::<Address>() else {
        return Address::NULL;
    };
    if cell.is_null() {
        return Address::NULL;
    }
    cell.read::<Address>().unwrap_or(Address::NULL)
}

/// Applies `activity` (1..3 its colour, 0 X4's reset) on this client's screen; true done.
/// Refused for client 1, an activity out of range, a thread other than the frame thread, failed pins or a fault.
pub fn apply(activity: i32) -> bool {
    let own = own_slot();
    if activity < 0
        || activity >= MODES.cast_signed()
        || own < 2
        || own > SLOTS.cast_signed()
        || !x4::gate::on_frame_thread()
    {
        STATE.refused.fetch_add(1, SeqCst);
        STATE.why.set(CText::of(c"refused"));
        return false;
    }
    if !pins() {
        STATE.refused.fetch_add(1, SeqCst);
        return false;
    }
    let controller = ui_controller();
    let written = guard::catch(Filter::AccessViolation, || {
        if activity == RESET {
            tint_reset(controller);
        } else {
            tint_set(activity);
        }
    });
    if written.is_err() {
        STATE.pins_ok.set(false);
        STATE.why.set(CText::of(c"fault"));
        STATE.refused.fetch_add(1, SeqCst);
        return false;
    }
    STATE.last_activity.set(activity);
    STATE.why.set(CText::of(c"-"));
    true
}

/// X4's reset (set_cockpit_tint resettodefault sethudcolors): no tint; the HUD colours reset if there is a controller.
fn tint_reset(controller: Address) {
    tint_write([0.0; 4]);
    if !controller.is_null() {
        c_api::hud_colours_reset(controller);
    }
    STATE.resets.fetch_add(1, SeqCst);
}

/// X4's set_cockpit_tint with the activity's colour: through the colour-blind transform, steady, no duration.
fn tint_set(activity: i32) {
    let mut argb = MODE_ARGB[activity.cast_unsigned() as usize];
    if let Some(map) = image::read_global::<Address>(&data::colour_map::global::INSTANCE)
        && !map.is_null()
    {
        c_api::colour_blind_apply(map, &mut argb);
    }
    tint_write(colour_of(argb));
    STATE.sets.fetch_add(1, SeqCst);
}

/// The cockpit colour of an ARGB word: red, green, blue as X4 scales a byte (f32, times 1/255), and 0.
fn colour_of(argb: u32) -> [f32; 4] {
    let scale = 1.0f32 / 255.0f32;
    let [_, red, green, blue] = argb.to_be_bytes();
    [f32::from(red) * scale, f32::from(green) * scale, f32::from(blue) * scale, 0.0]
}

/// Writes X4's tint globals in X4's order: the colour, frequency, end frequency, amplitude 0, duration -1.
fn tint_write(colour: [f32; 4]) {
    image::store_value::<[f32; 4]>(&data::cockpit_tint::global::COLOUR, colour);
    image::store_value::<f32>(&data::cockpit_tint::global::FREQUENCY, 0.0);
    image::store_value::<f32>(&data::cockpit_tint::global::END_FREQUENCY, 0.0);
    image::store_value::<f32>(&data::cockpit_tint::global::AMPLITUDE, 0.0);
    image::store_value::<f64>(&data::cockpit_tint::global::DURATION, -1.0);
}
