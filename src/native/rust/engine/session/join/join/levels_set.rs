//! X4's deflate level for one save call: native_gate_save_level for the periodic, milestone and player saves
//! (session/periodic_save), native_gate_join_save_level for the join save. deflateInit2_'s choice of the
//! default level is rewritten for the call and put back right after it; the file is a standard .xml.gz either
//! way. Bytes that are not the expected ones: X4's own level. Also this thread's block of X4's thread-local
//! data, where the thread clock and the RNG word live (the save copies the MoveWorker's onto the saving
//! thread).
use x4::data::zlib::proposed::DEFLATE_INIT_LEVEL_SITE_SIZE;
use x4::data::zlib::proposed::site::DEFLATE_INIT_LEVEL_SITE;
use x4::patch::{PAGE_EXECUTE_READWRITE, flush_code, protect_code};
use x4::{Address, image, tls};

use super::state::STATE;

/// The site's bytes (C's 11 of psave_level_form, DEFLATE_INIT_LEVEL_SITE_SIZE): `cmp edx, -1; mov esi, 6;
/// cmovne esi, edx` (the level asked, -1 meaning X4's default 6).
pub const FORM: [u8; 11] = [0x83, 0xfa, 0xff, 0xbe, 0x06, 0x00, 0x00, 0x00, 0x0f, 0x45, 0xf2];

const _: () = assert!(FORM.len() == DEFLATE_INIT_LEVEL_SITE_SIZE as usize);

/// C's join_tls_block: this thread's block of X4's thread-local data (TEB slot array, slot 0); NULL when the
/// thread has none.
pub fn thread_block() -> Address {
    tls::x4_block()
}

/// C's psave_level_site: the test's own 11 bytes when set (NULL unless they hold the form), else NULL before
/// the gate verified X4, else the site in X4's code when it holds the form.
pub fn site() -> Address {
    let test = STATE.level_test.get();
    if !test.is_null() {
        return if test.load_plain::<[u8; 11]>() == FORM { test } else { Address::NULL };
    }
    if image::base().is_null() {
        return Address::NULL;
    }
    let at = image::address(DEFLATE_INIT_LEVEL_SITE.rva);
    if at.load_plain::<[u8; 11]>() == FORM { at } else { Address::NULL }
}

/// C's psave_level_write: the 11 bytes at `at` (X4's code: writable, written, protection back, flushed; the
/// test's bytes as they are); false when the protection could not be raised.
fn write(at: Address, bytes: [u8; 11]) -> bool {
    let code = at != STATE.level_test.get();
    let old = if code {
        match protect_code(at, FORM.len(), PAGE_EXECUTE_READWRITE) {
            Some(old) => old,
            None => return false,
        }
    } else {
        0
    };
    at.store_plain(bytes);
    if code {
        let _ = protect_code(at, FORM.len(), old);
        flush_code(at, FORM.len());
    }
    true
}

/// What `begin` did for one save call.
pub enum Level {
    /// No level asked (0 or out of 1-9): X4's own, nothing counted.
    Own,
    /// A level asked, but the bytes are not the expected ones or could not be written: X4's own (C's
    /// ++*missing).
    Missing,
    /// The level written at this site (C's ++*saves); `end` puts X4's bytes back after the call.
    Written(Address),
}

/// C's save_level_begin: level 1-9 for the next save call (`mov esi, level` and a 6-byte nop over the
/// choice).
pub fn begin(level: i32) -> Level {
    if !(1..=9).contains(&level) {
        return Level::Own;
    }
    let site = site();
    let mine = [0xbe, level.to_le_bytes()[0], 0, 0, 0, 0x66, 0x0f, 0x1f, 0x44, 0x00, 0x00];
    if site.is_null() || !write(site, mine) {
        return Level::Missing;
    }
    Level::Written(site)
}

/// `begin` with C's counts: the site written (NULL for none), `saves` or `missing` raised by one.
pub fn begin_counted(level: i32, saves: &mut u32, missing: &mut u32) -> Address {
    match begin(level) {
        Level::Own => Address::NULL,
        Level::Missing => {
            *missing = missing.wrapping_add(1);
            Address::NULL
        }
        Level::Written(site) => {
            *saves = saves.wrapping_add(1);
            site
        }
    }
}

/// C's save_level_end: X4's bytes back at a site `begin` wrote.
pub fn end(site: Address) {
    if !site.is_null() {
        let _ = write(site, FORM);
    }
}
