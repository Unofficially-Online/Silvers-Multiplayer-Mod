//! An MD cue's identity: the FNV-1a 64 key and name of its static cue's path, cached per static cue and MD script
//! (C's determinism/scripts/md/cue_identity.h).
use core::ffi::c_char;

use x4::data::cue;
use x4::lockstep::mix;
use x4::{Address, image};

use super::c_api;
use super::memory_read::read_word;
use super::state::STATE;
use super::types::*;

/// The cue in `id.local` named and keyed (the name table first, the cue path on a miss); WHY_OK or the reason.
/// A name of the same static cue under another MD script is a replaced definition: that slot is renamed.
pub fn resolve_cue(id: &Identity) -> u32 {
    let cue = Address::new(id.local.get());
    let Some(vtable) = read_word(cue) else {
        return WHY_UNREADABLE;
    };
    if vtable as usize != image::address(cue::global::VTABLE.rva).value() {
        return WHY_FOREIGN;
    }
    let Some(definition) = read_word(cue.offset(cue::DEFINITION)).filter(|&d| d != 0) else {
        return WHY_UNREADABLE;
    };
    let definition = definition as usize;
    let Some(module) = read_word(Address::new(definition).offset(cue::MD_SCRIPT)).filter(|&m| m != 0) else {
        return WHY_UNREADABLE;
    };
    let module = module as usize;
    id.instance.set(u32::from(definition != cue.value()));
    id.script.set(MD_SCRIPT);
    let first = (mix(definition as u64) % NAME_SLOTS as u64) as usize;
    let mut slot = None;
    for n in 0..PROBES {
        let entry = &STATE.names[(first + n) % NAME_SLOTS];
        if entry.definition.get() == definition {
            if entry.module.get() == module {
                id.owner.set(entry.hash.get());
                id.name.set(entry.name.get());
                return WHY_OK;
            }
            // Same address, other module: a replaced definition.
            slot = Some(entry);
            break;
        }
        if entry.definition.get() == 0 {
            slot = Some(entry);
            break;
        }
    }
    // A miss reads the static cue's levels up to its root with the guarded copy, not one system call per read.
    let mut full = [0 as c_char; CUE_PATH_TEXT];
    let mut length = 0usize;
    if c_api::cue_path_named(definition, &mut full, &mut length) == 0 {
        return WHY_UNNAMED;
    }
    let hash = c_api::cue_path_key(&full, length);
    let n = length.min(NAME_BYTES - 1);
    let mut name = id.name.get();
    name[..n].copy_from_slice(&full[..n]);
    name[n] = 0;
    id.name.set(name);
    id.owner.set(hash);
    if let Some(slot) = slot {
        if slot.definition.get() == 0 {
            STATE.name_count.bump();
        }
        slot.definition.set(definition);
        slot.module.set(module);
        slot.hash.set(hash);
        slot.name.set(id.name.get());
    }
    WHY_OK
}
