//! X4's walk of Player::vfunc113 from an object up its parents: the first space with music, its music id.
use x4::Address;
use x4::data::{component, macro_data};

use super::c_api;
use super::state::STATE;

/// The music id of the first space parent of `start` with music; 0 none or an unreadable link (C:
/// laud_space_music). X4's own IsClass, filter test and macro data run here: a fault in them is the caller's.
pub fn space_music(start: Address) -> u64 {
    let functions = STATE.functions.get();
    let mut object = start;
    let mut depth = 0;
    while !object.is_null() && depth < super::types::WALK_DEPTH {
        let vtable = match object.read::<usize>() {
            Some(vtable) if vtable != 0 => Address::new(vtable),
            _ => return 0,
        };
        let is_class = match functions.is_class {
            Some(test) => Some(test),
            None => match vtable.offset(component::slot::IS_CLASS.offset()).read::<usize>() {
                Some(entry) => c_api::class_fn_at(Address::new(entry)),
                None => return 0,
            },
        };
        if is_class
            .is_some_and(|is_class| c_api::is_class(is_class, object, component::proposed::CLASS_SPACE))
        {
            let has_music = match functions.has_music {
                Some(test) => Some(test),
                None => match c_api::filter_test(functions.filter) {
                    Some(entry) => c_api::filter_fn_at(entry),
                    None => return 0,
                },
            };
            if has_music.is_some_and(|has_music| c_api::has_music(has_music, functions.filter, object)) {
                let space_macro = match object.offset(component::MACRO).read::<usize>() {
                    Some(space_macro) if space_macro != 0 => Address::new(space_macro),
                    _ => return 0,
                };
                let data = c_api::space_data(functions.space_data, space_macro);
                return if data.is_null() {
                    0
                } else {
                    data.offset(macro_data::proposed::MUSIC_ID).read::<u64>().unwrap_or(0)
                };
            }
        }
        object = match object.offset(component::PARENT.offset).read::<usize>() {
            Some(parent) => Address::new(parent),
            None => return 0,
        };
        depth += 1;
    }
    0
}
