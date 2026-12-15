//! The input container: one blob per slot and tick carries every input channel, a section per kind, in one
//! canonical encoding. Any other encoding of the same sections is refused (noncanonical).
use core::ffi::CStr;

use super::types::{
    CHAT_VERSION, FFI_VERSION, HYBRID_VERSION, JOIN_VERSION, KIND_CHAT, KIND_FFI, KIND_HITS, KIND_HYBRID,
    KIND_JOIN, KIND_MAPVIEW, KIND_NAVMESH, KIND_OCTREE, KIND_ORDERS, KIND_PILOT, KIND_SAVE, KIND_STOCK,
    KIND_UI, MAPVIEW_MAX_BYTES, MAPVIEW_OP_BYTES, MAPVIEW_VERSION, MUX_MAX_BYTES, MUX_TAG, MUX_VERSION,
    NAVMESH_BYTES, OCTREE_BYTES, PILOT_RECORD_BYTES, PILOT_RECORD_VERSION, SAVE_BYTES, SAVE_VERSION,
    STOCK_VERSION, Section, SectionBytes, Sections, UI_VERSION,
};

/// The answer of `mux_decode`: whether the blob is canonical, and the name of the first rule it broke ("ok").
#[derive(Clone, Copy, Debug)]
pub struct Decoded {
    /// Whether the blob is canonical.
    pub ok: bool,
    /// The cstr.
    pub why: &'static CStr,
}

/// A refusal with the rule it broke.
fn refuse(why: &'static CStr) -> Decoded {
    Decoded { ok: false, why }
}

/// An eight-byte header naming exactly the number of 14-byte cells that follow.
fn ids_ok(section: &[u8]) -> bool {
    let n = section.len();
    n >= 22
        && (n - 8).is_multiple_of(14)
        && section[0] == super::types::IDS_VERSION
        && usize::from(section[7]) == (n - 8) / 14
}

/// A map view section: length `1 + k * 6` for 1..4 sectors (at most 25 bytes), first byte its version.
fn mapview_ok(section: &[u8]) -> bool {
    let n = section.len();
    n > MAPVIEW_OP_BYTES
        && n <= MAPVIEW_MAX_BYTES
        && (n - 1).is_multiple_of(MAPVIEW_OP_BYTES)
        && section[0] == MAPVIEW_VERSION
}

/// The section at byte `at` of the blob, `length` long.
fn section_at(at: usize, length: usize) -> Section {
    Section { at: at as u32, len: length as u32 }
}

/// Decode sections in wire order, clearing the output on entry and on a noncanonical combination.
pub fn mux_decode(b: &[u8], out: &mut Sections) -> Decoded {
    let n = b.len();
    *out = Sections::default();
    if n > MUX_MAX_BYTES {
        return refuse(c"too_long");
    }
    if n == 0 {
        return Decoded { ok: true, why: c"ok" };
    }
    if b[0] == KIND_PILOT {
        if n != PILOT_RECORD_BYTES {
            return refuse(c"pilot_length");
        }
        out.pilot = section_at(0, n);
        return Decoded { ok: true, why: c"ok" };
    }
    if b[0] == KIND_ORDERS {
        out.orders = section_at(0, n);
        return Decoded { ok: true, why: c"ok" };
    }
    if b[0] != MUX_TAG {
        return refuse(c"channel");
    }
    if n < 2 || b[1] != MUX_VERSION {
        return refuse(c"version");
    }
    let mut last = 0u32;
    let mut sections = 0u32;
    let mut at = 2usize;
    while at < n {
        if n - at < 2 {
            return refuse(c"truncated");
        }
        let kind = b[at];
        let length = usize::from(b[at + 1]);
        at += 2;
        if u32::from(kind) <= last {
            return refuse(c"order");
        }
        if length == 0 || length > n - at {
            return refuse(c"section_length");
        }
        let here = section_at(at, length);
        let first = b[at];
        match kind {
            KIND_PILOT => {
                if length != PILOT_RECORD_BYTES || first != PILOT_RECORD_VERSION {
                    return refuse(c"pilot_length");
                }
                out.pilot = here;
            }
            KIND_HITS => out.hits = here,
            super::types::KIND_IDS => {
                if !ids_ok(&b[at..at + length]) {
                    return refuse(c"ids_length");
                }
                out.ids = here;
            }
            KIND_JOIN => {
                if first != JOIN_VERSION {
                    return refuse(c"join_version");
                }
                out.join = here;
            }
            KIND_NAVMESH => {
                if length != NAVMESH_BYTES {
                    return refuse(c"navmesh_length");
                }
                out.navmesh = here;
            }
            KIND_OCTREE => {
                if length != OCTREE_BYTES {
                    return refuse(c"octree_length");
                }
                out.octree = here;
            }
            KIND_ORDERS => {
                if first != KIND_ORDERS {
                    return refuse(c"orders_channel");
                }
                out.orders = here;
            }
            KIND_STOCK => {
                if first != STOCK_VERSION {
                    return refuse(c"stock_version");
                }
                out.stock = here;
            }
            KIND_UI => {
                if first != UI_VERSION {
                    return refuse(c"ui_version");
                }
                out.ui = here;
            }
            KIND_FFI => {
                if first != FFI_VERSION {
                    return refuse(c"ffi_version");
                }
                out.ffi = here;
            }
            KIND_HYBRID => {
                if first != HYBRID_VERSION {
                    return refuse(c"hybrid_version");
                }
                out.hybrid = here;
            }
            KIND_CHAT => {
                if first != CHAT_VERSION {
                    return refuse(c"chat_version");
                }
                out.chat = here;
            }
            KIND_SAVE => {
                if length != SAVE_BYTES || first != SAVE_VERSION {
                    return refuse(c"save_length");
                }
                out.save = here;
            }
            KIND_MAPVIEW => {
                if !mapview_ok(&b[at..at + length]) {
                    return refuse(c"mapview_length");
                }
                out.mapview = here;
            }
            _ => return refuse(c"kind"),
        }
        last = u32::from(kind);
        sections += 1;
        at += length;
    }
    let only_pilot_or_orders = !out.hits.present()
        && !out.navmesh.present()
        && !out.octree.present()
        && !out.stock.present()
        && !out.ui.present()
        && !out.ffi.present()
        && !out.hybrid.present()
        && !out.join.present()
        && !out.chat.present()
        && !out.save.present()
        && !out.mapview.present()
        && !out.ids.present();
    if sections == 0 || (sections == 1 && only_pilot_or_orders) {
        *out = Sections::default();
        return refuse(c"noncanonical");
    }
    Decoded { ok: true, why: c"ok" }
}

/// The one canonical blob for the sections: its length, 0 when they do not fit or are not valid.
pub fn mux_encode(input: &SectionBytes, out: &mut [u8]) -> usize {
    let capacity = out.len();
    let parts: [&[u8]; 14] = [
        input.pilot,
        input.chat,
        input.hits,
        input.ids,
        input.join,
        input.navmesh,
        input.octree,
        input.orders,
        input.stock,
        input.ui,
        input.save,
        input.ffi,
        input.hybrid,
        input.mapview,
    ];
    let sections = parts.iter().filter(|p| !p.is_empty()).count();
    if !input.pilot.is_empty() && input.pilot.len() != PILOT_RECORD_BYTES {
        return 0;
    }
    if !input.navmesh.is_empty() && input.navmesh.len() != NAVMESH_BYTES {
        return 0;
    }
    if !input.octree.is_empty() && input.octree.len() != OCTREE_BYTES {
        return 0;
    }
    if !input.stock.is_empty() && input.stock[0] != STOCK_VERSION {
        return 0;
    }
    if !input.ui.is_empty() && input.ui[0] != UI_VERSION {
        return 0;
    }
    if !input.ffi.is_empty() && input.ffi[0] != FFI_VERSION {
        return 0;
    }
    if !input.hybrid.is_empty() && input.hybrid[0] != HYBRID_VERSION {
        return 0;
    }
    if !input.join.is_empty() && input.join[0] != JOIN_VERSION {
        return 0;
    }
    if !input.chat.is_empty() && input.chat[0] != CHAT_VERSION {
        return 0;
    }
    if !input.save.is_empty() && (input.save.len() != SAVE_BYTES || input.save[0] != SAVE_VERSION) {
        return 0;
    }
    if !input.ids.is_empty() && !ids_ok(input.ids) {
        return 0;
    }
    if !input.mapview.is_empty() && !mapview_ok(input.mapview) {
        return 0;
    }
    if sections == 0 {
        return 0;
    }
    if sections == 1
        && input.hits.is_empty()
        && input.navmesh.is_empty()
        && input.octree.is_empty()
        && input.stock.is_empty()
        && input.ui.is_empty()
        && input.ffi.is_empty()
        && input.hybrid.is_empty()
        && input.join.is_empty()
        && input.chat.is_empty()
        && input.save.is_empty()
        && input.mapview.is_empty()
        && input.ids.is_empty()
    {
        let p = if input.pilot.is_empty() { input.orders } else { input.pilot };
        if p.len() > capacity || p.len() > MUX_MAX_BYTES {
            return 0;
        }
        out[..p.len()].copy_from_slice(p);
        return p.len();
    }
    const KINDS: [u8; 14] = [
        KIND_PILOT,
        KIND_CHAT,
        KIND_HITS,
        super::types::KIND_IDS,
        KIND_JOIN,
        KIND_NAVMESH,
        KIND_OCTREE,
        KIND_ORDERS,
        KIND_STOCK,
        KIND_UI,
        KIND_SAVE,
        KIND_FFI,
        KIND_HYBRID,
        KIND_MAPVIEW,
    ];
    if capacity < 2 {
        return 0;
    }
    out[0] = MUX_TAG;
    out[1] = MUX_VERSION;
    let mut at = 2usize;
    for (kind, part) in KINDS.iter().zip(parts.iter()) {
        if part.is_empty() {
            continue;
        }
        let length = part.len();
        if length > 255 || at + 2 + length > capacity || at + 2 + length > MUX_MAX_BYTES {
            return 0;
        }
        out[at] = *kind;
        out[at + 1] = length as u8;
        out[at + 2..at + 2 + length].copy_from_slice(part);
        at += 2 + length;
    }
    at
}

#[cfg(test)]
mod recycle_tests {
    /// Require the wire version and the exact number of declared cells.
    #[test]
    fn cells_need_a_version_and_matching_count() {
        let mut report = [0; 8 + 8 * 14];
        report[0] = 1;
        report[7] = 8;
        assert!(super::ids_ok(&report));
        assert!(!super::ids_ok(&report[..report.len() - 1]));
        report[7] = 1;
        assert!(!super::ids_ok(&report));
        assert!(super::ids_ok(&report[..22]));
        report[0] = 0;
        assert!(!super::ids_ok(&report[..22]));
    }
}
