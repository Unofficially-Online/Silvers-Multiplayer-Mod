//! The world hash's two navigation entries (session/world_hash/items.h): each still X4's own first bytes, or
//! our thunk's jump into its dispatch with the rest of X4's bytes kept. Read as every module reads
//! (read_local).
use x4::image;

use super::c_api;
use super::memory_read;

/// X4's first 8 bytes at each entry (`mov [rsp+10h], rbx; mov [rsp+...], rbp`).
const ORIGINAL: [u8; 8] = [0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x6c];
/// The 9.00 RVAs of the two entries.
const SITES: [u32; 2] = [0xea4c00, 0xe85360];
/// Where in the thunk page each entry's jump lands (its dispatch).
const DISPATCH: [usize; 2] = [2848, 3360];
/// The thunk slot the second entry's dispatch needs ready.
const SECOND_SLOT: u32 = 3328;
/// A rel32 jump's opcode.
const JMP_REL32: u8 = 0xe9;
/// A rel32 jump's length (the displacement counts from its end).
const JMP_LENGTH: usize = 5;

/// C's world_nav_live_prefixes: both entries are X4's bytes or a live jump of ours (see the module's
/// comment).
pub fn prefixes_verify() -> bool {
    for (index, (&site, &dispatch)) in SITES.iter().zip(DISPATCH.iter()).enumerate() {
        let at = image::address(site);
        let mut prefix = [0u8; 8];
        if !memory_read::read_local(at, &mut prefix) {
            return false;
        }
        if prefix == ORIGINAL {
            continue;
        }
        let thunk = c_api::thunk_page();
        let [opcode, d0, d1, d2, d3, ..] = prefix;
        if thunk.is_null() || opcode != JMP_REL32 || prefix[JMP_LENGTH..] != ORIGINAL[JMP_LENGTH..] {
            return false;
        }
        let displacement = i32::from_le_bytes([d0, d1, d2, d3]) as isize;
        let target = (at.value() + JMP_LENGTH).wrapping_add_signed(displacement);
        if target != thunk.value() + dispatch {
            return false;
        }
        // Site 0 had only the removed transition module's hook; site 1's dispatch needs its slot.
        if index == 0 || !c_api::thunk_slot_ready(SECOND_SLOT) {
            return false;
        }
    }
    true
}
