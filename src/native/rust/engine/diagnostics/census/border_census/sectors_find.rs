//! The sector of a script: the first sector up its entity's parents.
use x4::data::{ai_script_context, component, sector};
use x4::{Address, image};

use super::c_api::{self, SCRIPT_RNG_AI, ScriptRngFrame};

/// Parents followed up from one component, at most.
const DEPTH_MAX: u32 = 24;

/// The runtime ID of the first sector up the component's parents; 0 when there is none.
pub fn sector_of(component_at: usize) -> u64 {
    let mut object = component_at;
    let mut depth = 0;
    while object != 0 && depth < DEPTH_MAX {
        let at = Address::new(object);
        let mut vtable = 0u64;
        if c_api::script_rng_read(at, &mut vtable) == 0 {
            return 0;
        }
        if vtable as usize == image::p(sector::global::VTABLE.rva) as usize {
            let mut id = 0u64;
            return if c_api::script_rng_read(at.offset(component::RUNTIME_ID.offset), &mut id) != 0 {
                id
            } else {
                0
            };
        }
        let mut up = 0u64;
        if c_api::script_rng_read(at.offset(component::PARENT.offset), &mut up) == 0 {
            return 0;
        }
        object = up as usize;
        depth += 1;
    }
    0
}

/// The sector of an AI script's entity; 0 for MD and when there is none.
pub fn frame_sector(frame: &ScriptRngFrame) -> u64 {
    if frame.id.kind != SCRIPT_RNG_AI || frame.id.local == 0 {
        return 0;
    }
    let mut entity = 0u64;
    let at = Address::new(frame.id.local + ai_script_context::ENTITY);
    if c_api::script_rng_read(at, &mut entity) != 0 { sector_of(entity as usize) } else { 0 }
}
