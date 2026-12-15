//! The package's writer thread: the package built, written and hashed off the frame (the saver's JOIN_WRITING).
//! The saver hands its captured tables to the one job and goes on; the worker gzips the raw save first when there is
//! one (the package's header holds the gzip's SHA-256), then builds, writes and hashes the package and frees the
//! tables; a later step boundary waits for the thread, takes the results into the saver's state and frees the buffer.
use x4::{os, thread};

use super::c_api::{self, PATH_UNITS, PortableSha, TablesOut, WRITE_JOB};
use super::files_write;
use super::saves_compress;
use super::state::STATE;

/// Microseconds in a second (C's 1000000).
const MICROS: i64 = 1_000_000;

/// The worker's answer when the package was written (C's done = 1).
const DONE_WRITTEN: i32 = 1;

/// The worker's answer when anything failed (C's done = -1).
const DONE_FAILED: i32 = -1;

/// The microseconds since `start` on the performance counter of `frequency` (0 when Windows gave no frequency); the
/// counter is read either way, as C's.
fn micros_since(start: i64, frequency: i64) -> u64 {
    let now = os::performance_counter();
    if frequency == 0 {
        return 0;
    }
    (now.wrapping_sub(start).wrapping_mul(MICROS) / frequency) as u64
}

/// C's join_write_main on the writer thread: the raw save gzipped (its digest into the tables' header), the package
/// built (the tables freed), written and hashed; the status row's times; the answer published last.
pub fn write_run() {
    let job = WRITE_JOB;
    let frequency = os::performance_frequency();
    let start = os::performance_counter();
    let mut ok = true;
    if job.has_raw() {
        ok = saves_compress::save_gzip(job.raw(), job.gz(), job.save_sha(), job.save_bytes());
        if ok && job.has_tables() {
            job.tables_save_set();
        }
        STATE.gzip_us.set(micros_since(start, frequency));
    }
    if ok && job.has_tables() {
        let (built, data, size) = job.package_build();
        ok = built;
        job.portable_take();
        job.tables_free();
        if ok {
            job.data_set(data, size);
        } else if let Some(block) = data {
            block.free();
        }
    }
    ok = ok && files_write::file_write(job.path(), job.data());
    if ok {
        let mut digest = PortableSha::start();
        digest.update(job.data());
        digest.finish(job.sha());
    }
    STATE.write_us.set(micros_since(start, frequency));
    job.done_set(if ok { DONE_WRITTEN } else { DONE_FAILED });
}

/// Whether `path` (with its 0) is too long for the job's MAX_PATH units (C's wcslen(path) >= MAX_PATH).
fn too_long(path: &[u16]) -> bool {
    path.len() > PATH_UNITS
}

/// `path` (with its 0) copied into the job's `room` (C's wcscpy).
fn copy_path(room: &mut [u16], path: &[u16]) {
    room[..path.len()].copy_from_slice(path);
}

/// C's join_writer_start: `tables`, the package `path` and a raw save's `raw` / `gz` handed to a worker; false when one
/// still runs, a path is too long or no thread starts (the caller then works in the frame and keeps the tables).
pub fn write_start(path: Option<&[u16]>, tables: TablesOut, raw: Option<&[u16]>, gz: Option<&[u16]>) -> bool {
    if STATE.writer_thread.get().is_some() {
        return false;
    }
    let path = path.expect("join_writer_start: path (C's wcslen faults)");
    if too_long(path) {
        return false;
    }
    if let Some(raw) = raw
        && (too_long(raw) || too_long(gz.expect("join_writer_start: gz (C's wcslen faults)")))
    {
        return false;
    }
    let job = WRITE_JOB;
    job.clear();
    copy_path(job.path_room(), path);
    job.tables_take(&tables);
    if let Some(raw) = raw {
        copy_path(job.raw_room(), raw);
        copy_path(job.gz_room(), gz.expect("join_writer_start: gz (C's wcscpy faults)"));
        job.raw_mark();
    }
    let started = crate::diagnostics::mem_count::start(0, c_api::write_entry, job.address(), 0);
    STATE.writer_thread.set(started);
    if started.is_none() {
        job.clear();
        return false;
    }
    tables.clear();
    true
}

/// C's join_writer_poll at a step boundary: nothing while the saver is not writing or the worker runs; else the
/// thread closed, the package's (and gzip's) digest and size into the saver's state, the buffer freed, done or failed.
pub fn write_poll() {
    let job = WRITE_JOB;
    if !c_api::cap_writing() {
        return;
    }
    let Some(worker) = STATE.writer_thread.get() else {
        return;
    };
    if job.done_now() == 0 {
        return;
    }
    worker.wait(thread::WAIT_FOREVER);
    worker.close();
    STATE.writer_thread.set(None);
    let ok = job.done() == DONE_WRITTEN;
    if ok {
        c_api::cap_package_take();
    }
    if ok && job.has_raw() {
        c_api::cap_save_take();
    }
    job.data_free();
    if ok {
        c_api::cap_done();
    } else {
        c_api::cap_fail_write();
    }
}
