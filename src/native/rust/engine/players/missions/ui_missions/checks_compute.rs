//! A cue reference's check: its ID mixed with its script module's name, so a cue that differs between PCs under
//! the same ID is caught.
use x4::{Address, data};

use super::c_api;

/// FNV-1a 64's start value.
const FNV_OFFSET: u64 = 14_695_981_039_346_656_037;
/// FNV-1a 64's prime.
const FNV_PRIME: u64 = 1_099_511_628_211;
/// The module name's buffer (C's `char name[96]`).
const NAME_BYTES: usize = 96;

/// The ID with its script module's name: 0 when the module cannot be read, never a guessed check; never 0
/// otherwise (uimis_cue_check).
pub fn compute_check(cue: Address, id: u64) -> u32 {
    if cue.is_null() {
        return 0;
    }
    let definition = match cue.offset(data::cue::DEFINITION).read::<usize>() {
        Some(definition) if definition != 0 => definition,
        _ => return 0,
    };
    let module = match Address::new(definition).offset(data::cue_definition::proposed::MODULE).read::<usize>()
    {
        Some(module) if module != 0 => module,
        _ => return 0,
    };
    let mut name = [0u8; NAME_BYTES];
    if !c_api::module_name(module.wrapping_add(data::script_module::proposed::NAME), &mut name) {
        return 0;
    }
    let mut hash = FNV_OFFSET;
    for &byte in name.iter().take_while(|&&byte| byte != 0) {
        hash = (hash ^ u64::from(byte)).wrapping_mul(FNV_PRIME);
    }
    c_api::mix(hash ^ id) as u32 | 1
}
