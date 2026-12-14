//! Resolve an AI script's owning entity to a registered fixture through at most sixteen links.
use x4::Address;
use x4::data::{ai_script_context, component};

use super::c_api;
use super::types::ACTORS;

/// A one-based fixture number. The registry observes even a successfully read null entity.
pub fn actor(context: Address) -> Option<u32> {
    let mut entity = Address::new(context.offset(ai_script_context::ENTITY).read::<usize>()?);
    c_api::observe_chain(entity);
    for _ in 0..16 {
        if entity.is_null() {
            return None;
        }
        let id = entity.offset(component::RUNTIME_ID.offset).read::<u64>()?;
        for index in 0..ACTORS as u32 {
            if entity == c_api::actor_component(index) && id == c_api::actor_id(index) {
                return Some(index + 1);
            }
        }
        let parent = Address::new(entity.offset(component::PARENT.offset).read::<usize>()?);
        if parent == entity {
            return None;
        }
        entity = parent;
    }
    None
}
