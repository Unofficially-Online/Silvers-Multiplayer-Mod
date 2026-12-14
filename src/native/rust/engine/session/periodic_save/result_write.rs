//! gate.save_file and gate.save_result's texts: save T's file once its hash is done, and the state row
//! state|T|bytes|sha256|save_ms|why (C's psave_file, psave_result).
use x4::Row;

use super::c_api;
use super::jobs_find;
use super::state::STATE;
use super::types::{DONE, FAILED, HEX_BYTES, STATE_NAMES};

/// Save T's file once its hash is done (T 0: the newest such): mpsave/s<T>.xml or .xml.gz; C's answer: the
/// length, 0 before the hash, without a job or when it does not fit (C's psave_file).
pub fn file(tick: u64, row: &mut Row<'_>) -> usize {
    let Some(index) = jobs_find::job_of(tick) else {
        return 0;
    };
    let job = &STATE.jobs[index];
    if jobs_find::state(job) != DONE {
        return 0;
    }
    row.append_text("mpsave/").append_chars(&job.name.get()).append_text(".");
    row.append_text(if job.written_raw.get() != 0 { "xml" } else { "xml.gz" });
    answer(row)
}

/// The result row (T 0: the last arming's, 'saved' once X4's save is made; T: save T's job, or the arming when it
/// is T and has no job, else idle); C's answer as for `file` (C's psave_result).
pub fn result(tick: u64, row: &mut Row<'_>) -> usize {
    let found = if tick != 0 { jobs_find::job_of(tick) } else { None };
    if let Some(index) = found {
        let job = &STATE.jobs[index];
        let state = jobs_find::state(job);
        let mut sha = [0u8; HEX_BYTES];
        sha[0] = b'-';
        if state == DONE {
            c_api::hex32(&job.sha.get(), &mut sha);
        }
        let why = job.why.get();
        row.append_text(STATE_NAMES[state as usize]).append_text("|").append_u64(job.tick.get());
        row.append_text("|").append_u64(if state == DONE { job.bytes.get() } else { 0 });
        row.append_text("|").append_chars(&sha).append_text("|").append_u64(job.save_us.get() / 1000);
        row.append_text("|");
        if state == FAILED && why[0] != 0 {
            row.append_chars(&why);
        } else {
            row.append_text("-");
        }
    } else if tick == 0 || tick == STATE.arming.tick.get() {
        let arming = &STATE.arming;
        let why = arming.why.get();
        row.append_text(STATE_NAMES[arming.state.get() as usize])
            .append_text("|")
            .append_u64(arming.tick.get());
        row.append_text("|0|-|").append_u64(arming.save_us.get() / 1000).append_text("|");
        if why[0] != 0 {
            row.append_chars(&why);
        } else {
            row.append_text("-");
        }
    } else {
        row.append_text("idle|").append_u64(tick).append_text("|0|-|0|-");
    }
    answer(row)
}

/// C's `n > 0 && (size_t)n < capacity ? n : 0` over the row.
fn answer(row: &Row<'_>) -> usize {
    usize::try_from(row.end()).unwrap_or(0)
}
