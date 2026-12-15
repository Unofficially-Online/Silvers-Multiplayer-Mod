//! Render counter exports and the original C formatter and pin signatures used by the native tests.
use x4::Address;
use x4::c::{c_char, c_int, c_uint, flag, refer_slice, slice_mut};
use x4::data::render_statistics::global::BLOCK;
use x4::data::render_statistics::proposed::WORDS;
use x4::data::render_statistics::proposed::site::{INCREMENT_OPCODE, INIT_SITE, LOD_INCREMENT_SITE};

use super::{lua_export, pins_check, words_write};

x4::c_api! {
    module "diagnostics/census/render_stats" prefix x4rstats;
    functions {
        fn rstats_target(base: *const u8, site: c_uint, length: c_uint) -> c_int =
            pins_check::target(Address::new(base as usize), site, length) as c_int;
        fn rstats_pins(base: *const u8) -> c_int = flag(pins_check::pins(Address::new(base as usize)));
        fn rstats_format(words: *const u32, count: c_uint, out: *mut c_char, capacity: usize) -> c_int =
            words_write::format(refer_slice(words, count as usize), slice_mut(out.cast(), capacity))
                .unwrap_or(0) as c_int;
    }
    lua {
        lua_render_stats = lua_export::render_stats;
    }
    constants {
        RSTATS_BLOCK = BLOCK.rva;
        RSTATS_WORDS = WORDS;
        RSTATS_INIT = INIT_SITE.rva;
        RSTATS_LOD_INC = LOD_INCREMENT_SITE.rva;
        RSTATS_EFFECT_INC = INCREMENT_OPCODE.rva;
    }
}
