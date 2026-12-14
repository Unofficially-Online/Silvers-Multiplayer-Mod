//! What the C unit sees of the player-gone guard while C code still reads it (tools/dev/rust_shell.py): the
//! state mass_traffic's row and the tests read and write, the guard X4 calls through the stubs, install /
//! remove and the site helpers the test uses; stats.issued and the crash note's write.
use core::ffi::c_void;

use x4::c::*;
use x4::data::player;
use x4::hook::Code;
use x4::patch::CodePage;
use x4::{Address, CText};

use super::state::STATE;
use super::types::{NOTES, PAGE, SITES, STUB};
use super::{guard_call, guard_install, site_read};

/// The guard's code as the stubs jump to it (C's `(void *)pgone_call`: the shell's name of the Rust entry).
pub fn call_entry() -> Code {
    Code::from_c(call_entry_c().as_c().cast()).expect("pgone_call")
}

/// The crash note's write of one line (C's crash_note_write).
pub fn note_write(line: &[u8]) {
    crash_note_write(line.as_ptr().cast(), line.len() as c_int);
}

x4::c_api! {
    module "players/player_gone" prefix x4pgone;
    state {
        pgone_original: Option<extern "C" fn(Opaque, Opaque)> = STATE.original;
        pgone_stubs: *mut u8 = STATE.stubs;
        pgone_installed: c_int = STATE.installed;
        pgone_stage: CText = STATE.stage;
        pgone_passed: Volatile<i64> = STATE.passed;
        pgone_skipped: Volatile<i64> = STATE.skipped;
    }
    functions {
        #[return_address] fn pgone_call(player: Opaque, objects: Opaque, ret: Address) =
            guard_call::call(player, objects, ret);
        fn pgone_install() -> c_int = flag(guard_install::install());
        fn pgone_remove() -> c_int = flag(guard_install::remove());
        fn pgone_stub(i: c_uint) -> Address = site_read::stub(i as usize);
        fn pgone_rel_to(i: c_uint, target: *const c_void) -> i32 =
            site_read::rel_to(i as usize, Address::new(target as usize));
        fn pgone_site_state(i: c_uint) -> c_int = site_read::site_state(i as usize).number();
    }
    imports {
        fn stats_issued() -> u64 = "stats.issued";
        fn call_entry_c() -> Address = "(unsigned char *)(void *)pgone_call";
        fn crash_note_write(text: *const c_char, length: c_int) = "crash_note_write(text, length)";
    }
    constants {
        PGONE_TARGET = player::proposed::function::HAND_OBJECTS.rva;
        PGONE_SITES = SITES.len();
        PGONE_STUB = STUB;
        PGONE_PAGE = PAGE;
        PGONE_NOTES = NOTES;
    }
}

/// The stub page C reads as `unsigned char *` is our CodePage type (layout check for `pgone_stubs`).
const _: () = assert!(size_of::<Option<CodePage<PAGE>>>() == size_of::<*mut u8>());
