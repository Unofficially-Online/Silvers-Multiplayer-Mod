//! An NPC trace's cue name: the encoded path of the static cue behind an execution's cue value (tag 0x5d, payload
//! cue + 0xb0), cached for the NPC use cases in npc_action's npc_names (open addressing from the definition), a
//! refused path counted and unnamed (C's npc_cue_name_with). A missing name never silently drops a cue.
use x4::data::{cue, exec_state};
use x4::image;

use super::c_api;
use super::paths_walk::path_with;
use super::refusals_write::refused;
use super::strings_read::{npc_string, read_to};
use super::types::{DEF, MODULE_TEXT, NAME_LIMIT, NPC_MODULE, NPC_TEXT, Path, ReadFn, SCRIPT, SCRIPT_NAME};

/// The trace answers: unreadable identity.
pub const UNREADABLE: i32 = 0;
/// A named NPC module cue (or any cue when not `npc_only`).
pub const NAMED: i32 = 1;
/// A known different module or context.
pub const FOREIGN: i32 = 2;

/// The text before its NUL.
fn until_nul(text: &[u8]) -> &[u8] {
    text.iter().position(|&c| c == 0).map_or(text, |end| &text[..end])
}

/// The cue name of `exec` into `out` (C's `char out[256]`, written only when named): UNREADABLE, NAMED or FOREIGN
/// (a cue of another module when `npc_only`, or no cue context).
pub fn cue_name_with(read: ReadFn, exec: usize, out: &mut [u8], npc_only: bool) -> i32 {
    let mut tag = 0u32;
    if !read_to(read, exec.wrapping_add(exec_state::CONTEXT_TYPE), &mut tag) {
        return UNREADABLE;
    }
    if tag != cue::CONTEXT_REF_TYPE {
        return FOREIGN;
    }
    let (mut value, mut definition, mut module) = (0usize, 0usize, 0usize);
    if !read_to(read, exec.wrapping_add(exec_state::CONTEXT_DATA), &mut value)
        || value < cue::SCRIPT_REF_BASE
        || !read_to(read, (value - cue::SCRIPT_REF_BASE).wrapping_add(DEF), &mut definition)
        || definition == 0
        || !read_to(read, definition.wrapping_add(SCRIPT), &mut module)
        || module == 0
    {
        return UNREADABLE;
    }
    let mut module_name = [0u8; MODULE_TEXT];
    if !npc_string(read, module.wrapping_add(SCRIPT_NAME), &mut module_name) {
        return UNREADABLE;
    }
    let cache = until_nul(&module_name) == NPC_MODULE;
    if npc_only && !cache {
        return FOREIGN;
    }
    let mut slot = (definition >> 4) % NAME_LIMIT;
    if cache {
        for count in 0..NAME_LIMIT {
            let held = c_api::name_definition(slot);
            if held == definition {
                let cue = c_api::name_cue(slot);
                let n = cue.len();
                out[..n].copy_from_slice(cue);
                out[n] = 0;
                return NAMED;
            }
            if held == 0 {
                break;
            }
            if count + 1 == NAME_LIMIT {
                return UNREADABLE;
            }
            slot = (slot + 1) % NAME_LIMIT;
        }
    }
    let mut p = Path::default();
    let mut text = [0u8; NPC_TEXT];
    let vtable = image::address(cue::global::VTABLE.rva).value();
    if !path_with(read, vtable, definition, Some(&mut text), &mut p) {
        refused(&p);
        return UNREADABLE;
    }
    let named = until_nul(&text);
    out[..named.len()].copy_from_slice(named);
    out[named.len()] = 0;
    if cache {
        c_api::name_store(slot, definition, &text);
    }
    NAMED
}
