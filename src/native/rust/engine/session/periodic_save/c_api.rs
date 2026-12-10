//! What the C unit sees of the periodic save (core/gate.c's boundary, the tests, the kept C part), and what the
//! module asks of C: the gate's counters and the UI thread's acceptance, join's folder text, pins, TLS block and
//! save level, the area jobs' window, hex32, and the kept C part (periodic_save/c_kept.h: the volume, X4's
//! compress byte, the engine's checks and save and a job's file work; types.h's mpsave folder macro).
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use core::ffi::c_void;

use x4::CText;
use x4::c::*;

use super::state::STATE;
use super::types::*;
use super::{jobs_find, lua_export, result_write, save_apply, save_arm};

x4::c_api! {
    module "session/periodic_save" prefix x4psave;
    state {
        psave: Arming = STATE.arming;
        psave_jobs: [Job; 9] = STATE.jobs;
        psave_job_seq: c_uint = STATE.job_seq;
        psave_saves: Volatile<c_long> = STATE.saves;
        psave_failures: Volatile<c_long> = STATE.failures;
        psave_raw_missing: c_uint = STATE.raw_missing;
        psave_jobs_inline: c_uint = STATE.jobs_inline;
        psave_level_missing: c_uint = STATE.level_missing;
        psave_level_saves: c_uint = STATE.level_saves;
        psave_gzip_saves: Volatile<c_long> = STATE.gzip_saves;
        psave_gzip_failed: Volatile<c_long> = STATE.gzip_failed;
        psave_gzip_level: c_uint = STATE.gzip_level;
        psave_gzip_us_last: Volatile<i64> = STATE.gzip_us_last;
        psave_gzip_volume_test: c_int = STATE.gzip_volume_test;
        psave_hold_test: *mut c_void = STATE.hold_test;
        psave_flag_test: *mut u8 = STATE.flag_test;
        psave_checks: Option<extern "C" fn(*mut c_char, usize) -> c_int> = STATE.checks;
        psave_save: Option<extern "C" fn(*const c_char, *const c_char) -> c_int> = STATE.save;
    }
    functions {
        fn psave_job_state(j: *mut Job) -> c_int = jobs_find::state(refer(j).expect("j"));
        fn psave_job_of(tick: u64) -> *mut Job = job_pointer(jobs_find::job_of(tick));
        fn psave_arm_at(tick: u64, drop: u64, folder: *const u16, worker_tls: usize) =
            save_arm::arm_at(tick, drop, refer_slice(folder, PATH_UNITS - 1), worker_tls);
        fn psave_arm(tick: u64, folder: *const c_char, drop: u64, raw: c_int, level: c_int) -> c_int =
            save_arm::arm(tick, CText::from_c(folder), drop, raw, level);
        fn psave_boundary(completed: u64) = save_apply::boundary(completed);
        fn psave_file(tick: u64, out: *mut c_char, capacity: usize) -> usize =
            result_write::file(tick, &mut x4::Row::begin_c(out, capacity));
        fn psave_result(tick: u64, out: *mut c_char, capacity: usize) -> usize =
            result_write::result(tick, &mut x4::Row::begin_c(out, capacity));
    }
    lua {
        lua_save_arm = lua_export::save_arm;
        lua_save_file = lua_export::save_file;
        lua_save_result = lua_export::save_result;
    }
    imports {
        fn gate_active() -> c_int = "stats.active";
        fn accept_ui() -> c_int = "accept_ui()";
        fn booting() -> c_int = "(boot_mode && boot_phase < 3)";
        fn issued() -> u64 = "stats.issued";
        fn join_wide_c(folder: CText, wide: *mut u16, capacity: usize) -> c_int = "join_wide(folder, wide, capacity)";
        fn join_tls_block() -> usize = "(uintptr_t)join_tls_block()";
        fn join_pins_pristine() -> c_int = "join_pins_pristine()";
        fn join_pins_baseline() -> c_int = "join_pins_baseline()";
        fn gzip_volume_c(folder: *const u16) -> c_int = "psave_gzip_volume(folder)";
        fn checks_native() -> Option<extern "C" fn(*mut c_char, usize) -> c_int> = "psave_checks_native";
        fn save_native() -> Option<extern "C" fn(*const c_char, *const c_char) -> c_int> = "psave_save_native";
        fn mpsave_folder_c(dir: *mut u16) -> c_int = "PSAVE_MPSAVE_FOLDER(dir, psave.folder)";
        fn compress_flag_c() -> *mut u8 = "psave_compress_flag()";
        fn level_begin_c(level: c_int) -> Opaque = "save_level_begin(level, &psave_level_saves, &psave_level_missing)";
        fn level_end_c(site: Opaque) = "save_level_end(site)";
        fn job_run_c(index: usize) = "psave_job_run(&psave_jobs[index])";
        fn hex32_c(raw: *const u8, out: *mut c_char) = "hex32(raw, out)";
        fn area_window_at(tick: u64, now: u64) = "areaj_window_at(tick, now)";
    }
    constants {
        PSAVE_IDLE = IDLE;
        PSAVE_ARMED = ARMED;
        PSAVE_DONE = DONE;
        PSAVE_FAILED = FAILED;
        PSAVE_SAVED = SAVED;
        PSAVE_HASHING = HASHING;
        PSAVE_JOBS = JOBS;
        MAX_PATH = PATH_UNITS;
        THREAD_PRIORITY_BELOW_NORMAL = BELOW_NORMAL;
    }
    layouts {
        type psave_state = Arming { state: state, raw: raw, level: level, gzip: gzip, tick: tick, drop: drop,
            save_us: save_us, mw_tls: mw_tls, folder: folder, name: name, why: why };
        type psave_job = Job { state: state, first_gz: first_gz, written_raw: written_raw, gzip: gzip, seq: seq,
            tick: tick, drop: drop, bytes: bytes, save_us: save_us, gzip_us: gzip_us, folder: folder, name: name,
            why: why, sha: sha, thread: thread };
    }
    c_includes {
        "session/periodic_save/c_kept.h";
    }
}

const _: () = assert!(JOBS + 1 == 9);

/// psave_job_of's answer: the job's address in the state, NULL for none.
fn job_pointer(found: Option<usize>) -> *mut Job {
    match found {
        Some(index) => core::ptr::from_ref(&STATE.jobs[index]).cast_mut(),
        None => core::ptr::null_mut(),
    }
}

/// join_wide over our buffer: `utf8` to UTF-16 in at most `capacity` units with its 0 (1 converted).
pub fn join_wide(utf8: CText, wide: &mut [u16], capacity: usize) -> c_int {
    join_wide_c(utf8, wide.as_mut_ptr(), capacity)
}

/// The kept C volume check of our wide folder (psave_gzip_volume: 1 an SSD with room).
pub fn gzip_volume(folder: &[u16]) -> c_int {
    gzip_volume_c(folder.as_ptr())
}

/// The engine's checks: psave_checks, the kept C native until a test puts its own (filled at first use); 1 go on.
pub fn checks(why: &mut [u8]) -> c_int {
    let checks = STATE.checks.get().or_else(|| {
        STATE.checks.set(checks_native());
        STATE.checks.get()
    });
    checks.expect("psave_checks")(why.as_mut_ptr().cast::<c_char>(), why.len())
}

/// X4's save of `file` with `title`: psave_save, the kept C native until a test puts its own; 1 saved.
pub fn save(file: &[u8], title: &[u8]) -> c_int {
    let save = STATE.save.get().or_else(|| {
        STATE.save.set(save_native());
        STATE.save.get()
    });
    save.expect("psave_save")(file.as_ptr().cast::<c_char>(), title.as_ptr().cast::<c_char>())
}

/// X4's compresssaves byte (or the tests' own); None when the save's read of it is not where it should be.
pub fn compress_flag() -> Option<Word<u8>> {
    Word::from_c(compress_flag_c())
}

/// The save folder's mpsave folder made or there (types.h's PSAVE_MPSAVE_FOLDER over a MAX_PATH buffer): 1.
pub fn mpsave_folder() -> c_int {
    let mut dir = [0u16; PATH_UNITS];
    mpsave_folder_c(dir.as_mut_ptr())
}

/// join's save_level_begin with our counts: the written level site to hand back, or a null site.
pub fn level_begin(level: c_int) -> Opaque {
    level_begin_c(level)
}

/// join's save_level_end: X4's own level back at `site` (nothing for a null site).
pub fn level_end(site: Opaque) {
    level_end_c(site);
}

/// The kept C job run of job `index` (its hash, the older save's drop, its state).
pub fn job_run(index: usize) {
    job_run_c(index);
}

/// hex32: the hash in hex into our 65 bytes.
pub fn hex32(raw: &[u8; SHA_BYTES], out: &mut [u8; HEX_BYTES]) {
    hex32_c(raw.as_ptr(), out.as_mut_ptr().cast::<c_char>());
}
