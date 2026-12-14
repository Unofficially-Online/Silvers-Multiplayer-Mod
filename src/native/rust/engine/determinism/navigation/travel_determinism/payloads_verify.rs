//! The job payload check: only RunPass's own batch jobs run inline.
use x4::Address;
use x4::data::{job_payload, pathing_job};

/// The payload holds a batch, the batch job `body` as its function and no cleanup (C's travel_payload_ok); guarded
/// reads in C's order.
pub fn verify_payload(payload: Address, body: Address) -> bool {
    if payload.is_null() {
        return false;
    }
    let Some(batch) = payload.offset(job_payload::proposed::BATCH).read::<u64>() else {
        return false;
    };
    let Some(function) = payload.offset(job_payload::proposed::BODY).read::<u64>() else {
        return false;
    };
    let Some(cleanup) = payload.offset(pathing_job::proposed::PAYLOAD_CLEANUP).read::<u64>() else {
        return false;
    };
    batch != 0 && function == body.value() as u64 && cleanup == 0
}
