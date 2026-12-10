//! Arming (gate.hud_boxes after gate.player_colours) and the stop.
use core::ffi::c_char;

use x4::CText;
use x4::c::Opaque;

use super::c_api;
use super::state::STATE;
use super::types::{MARKER, NO_REF};

/// C's strstr(chunk, MARKER) on the NUL-ended chunk: the marker before the chunk's first NUL.
fn has_marker(chunk: &[u8]) -> bool {
    let text = chunk.split(|byte| *byte == 0).next().unwrap_or(&[]);
    text.windows(MARKER.to_bytes().len()).any(|window| window == MARKER.to_bytes())
}

/// Arm once with `chunk` (None: NULL, empty or too long for the room): true, or false with the reason; the reason
/// is "-" when armed (C: hbox_arm).
pub fn arm(chunk: Option<&[u8]>) -> (bool, CText) {
    if STATE.armed.is_set() {
        return (true, CText::of(c"-"));
    }
    if c_api::colours_armed() == 0 || c_api::colours_elapsed_installed() == 0 {
        return (false, CText::of(c"needs_player_colours"));
    }
    let Some(chunk) = chunk.filter(|chunk| has_marker(chunk)) else {
        return (false, CText::of(c"chunk"));
    };
    if c_api::colours_lua_api() == 0 || c_api::boxes_lua_api() == 0 {
        return (false, CText::of(c"lua_api"));
    }
    STATE.chunk.with_mut(|room| {
        for (to, from) in room.iter_mut().zip(chunk) {
            *to = *from as c_char;
        }
        room[chunk.len()] = 0;
    });
    STATE.chunk_size.set(chunk.len());
    STATE.off.set(false);
    STATE.reference.set(NO_REF);
    STATE.lua.set(Opaque::NULL);
    STATE.why.set(CText::of(c"-"));
    STATE.armed.set(true);
    (true, CText::of(c"-"))
}

/// The stop (player_colours' restore): disarmed, the kept state forgotten (C: hbox_restore).
pub fn restore() {
    STATE.armed.set(false);
    STATE.reference.set(NO_REF);
    STATE.lua.set(Opaque::NULL);
    STATE.step_valid.set(false);
}
