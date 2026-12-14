//! The map's and the HUD radar's icon colour: an object of the set drawn in its player's colour where X4 chose a
//! relation colour.
use x4::data::{component, map_palette};
use x4::{Address, Ordering};

use super::codes_find::code_of;
use super::state::STATE;

/// The colour word's upper half (X4's glow), kept.
const GLOW: u64 = !0u64 << 32;
/// The colour's alpha byte, kept.
const ALPHA: u64 = 255 << 24;
/// The colour's red, green and blue bytes, ours.
const RGB: u32 = (1 << 24) - 1;

/// After X4's colour in `out` for `object`: an object of the set whose colour is one of `palette`'s relation
/// colours gets its code's RGB, alpha and glow kept (pcol_map_hook's part after X4's own).
pub fn icon_recolour(out: Address, object: Address, palette: Address) {
    if STATE.count.load(Ordering::SeqCst) <= 0 || out.is_null() || object.is_null() || palette.is_null() {
        return;
    }
    let id: u64 = object.offset(component::RUNTIME_ID.offset).load_plain();
    let code = code_of(id);
    if code == 0 {
        return;
    }
    let colour: u64 = out.load_plain();
    let mut at = map_palette::proposed::RELATION_FIRST;
    while at <= map_palette::proposed::RELATION_LAST {
        let entry: u64 = palette.offset(at).load_plain();
        if entry == colour {
            let rgb = u64::from(STATE.rgb.at(code as usize) & RGB);
            out.store_plain((colour & GLOW) | (colour & ALPHA) | rgb);
            STATE.icon_hits.fetch_add(1, Ordering::SeqCst);
            return;
        }
        at += 8;
    }
    STATE.icon_kept.fetch_add(1, Ordering::SeqCst);
}
