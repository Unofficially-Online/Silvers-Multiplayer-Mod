//! Recording the batch jobs (C: ppar_record): RunPass's QueueJob calls come here through the travel module's
//! hook, inside RunPass's queue loop on the pathing thread; nothing runs now, the wait runs the pass.
use x4::Address;

use super::state::STATE;
use super::tables_make::fail_at;
use super::types::{JOB_EMPTY, MAX_BATCHES};

/// A batch's member count in X4's batch record.
const BATCH_MEMBERS: usize = 8;

/// The job of `payload` (its first word: X4's batch) recorded; false: refused (the caller queues it natively
/// and the gate stops).
pub fn record(payload: Address) -> bool {
    if !STATE.pass_open.is_set() {
        STATE.pass_open.set(true);
        STATE.count.set(0);
    }
    let count = STATE.count.get();
    if count as usize >= MAX_BATCHES {
        fail_at(c"batches");
        return false;
    }
    let mut job = JOB_EMPTY;
    job.batch = payload.load_plain::<usize>();
    let members =
        if job.batch == 0 { None } else { Address::new(job.batch).offset(BATCH_MEMBERS).read::<u64>() };
    let Some(members) = members else {
        STATE.jobs.set_at(count as usize, job);
        fail_at(c"batch");
        return false;
    };
    job.members = members;
    job.ordinal = count + 1;
    STATE.jobs.set_at(count as usize, job);
    STATE.count.set(count + 1);
    true
}
