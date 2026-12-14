//! The permanent C table and the only routines that write or compare slot bytes.
use core::ffi::{c_int, c_uint};
use core::ptr;

use ::x4::Address;
use ::x4::c::{flag, refer, refer_slice};

use super::super::thunk_unwind::UnwindRecipe;
use super::types::{
    DEADLINE, JUMP, NESTED, PAIR, POINTER, READY, ROTATION_FORWARD, Recipe, TRAMPOLINE, UNWIND_PAIR,
    UNWIND_TRAMPOLINE,
};
use super::{recipe_check, slots_prepare};

/// The rows and their callback addresses remain in a single immutable C table.
pub fn recipes() -> &'static [Recipe] {
    refer_slice(table_c(), count_c())
}

/// The unwind recipe when this slot has one.
pub fn unwind(offset: u32) -> Option<&'static UnwindRecipe> {
    refer(unwind_c(offset))
}

/// Emit one slot on the private page through the selected writer.
pub fn emit(out: Address, recipe: &Recipe) -> bool {
    emit_c(out.as_c(), recipe) != 0
}

/// Emit the same recipe into a caller's local comparison buffer.
pub fn emit_expected(out: &mut [u8], recipe: &Recipe) -> bool {
    emit_c(out.as_mut_ptr(), recipe) != 0
}

/// Check exactly the occupied bytes, using the gate's current page.
pub fn matches(offset: u32, expected: &[u8], size: u32) -> bool {
    matches_c(offset, expected.as_ptr(), size) != 0
}

::x4::c_api! {
    module "x4/thunk_emit" prefix x4themit;
    functions {
        fn thunk_recipe_valid(r: *const Recipe) -> c_int = flag(refer(r).is_some_and(recipe_check::valid));
        fn thunk_prepare_page(page: Address) -> c_int = flag(slots_prepare::prepare(page));
        fn thunk_recipe_at(offset: c_uint) -> *const Recipe =
            slots_prepare::find(offset).map_or(ptr::null(), ptr::from_ref);
        fn thunk_slot_ready(offset: c_uint) -> c_int = flag(slots_prepare::ready(offset));
    }
    imports {
        fn table_c() -> *const Recipe = "thunk_recipes";
        fn count_c() -> usize = "sizeof(thunk_recipes) / sizeof(*thunk_recipes)";
        fn unwind_c(offset: c_uint) -> *const UnwindRecipe = "thunk_unwind_at(offset)";
        fn emit_c(out: *mut u8, recipe: *const Recipe) -> c_int = "thunk_emit_slot(out, recipe)";
        fn clear_page(page: Address) = "thunk_clear_page(page)";
        fn finish_page(page: Address) = "thunk_finish_page(page)";
        fn matches_c(offset: c_uint, expected: *const u8, size: c_uint) -> c_int =
            "thunk_bytes_match(offset, expected, size)";
    }
    constants {
        THUNK_JUMP = JUMP;
        THUNK_POINTER = POINTER;
        THUNK_TRAMPOLINE = TRAMPOLINE;
        THUNK_PAIR = PAIR;
        THUNK_NESTED = NESTED;
        THUNK_DEADLINE = DEADLINE;
        THUNK_READY = READY;
        THUNK_UNWIND_TRAMPOLINE = UNWIND_TRAMPOLINE;
        THUNK_UNWIND_PAIR = UNWIND_PAIR;
        THUNK_ROTATION_FORWARD = ROTATION_FORWARD;
    }
    layouts {
        type thunk_recipe = Recipe {
            offset: offset, size: size, kind: kind, entry: entry, prefix_size: prefix_size,
            dispatch: dispatch, target: target, prefix: prefix,
        };
        type thunk_unwind_recipe = UnwindRecipe {
            offset: offset, prefix_size: prefix_size, info_offset: info_offset,
            info_size: info_size, info: info,
        };
    }
    c_includes {
        "x4/thunk_emit/b5.h";
    }
}
