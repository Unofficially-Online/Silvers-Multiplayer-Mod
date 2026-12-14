//! The three QueueJob calls come here (C's areaj_queue / areaj_queue_impl, simulation thread): a site's own job
//! runs at once on the asking thread (the area job is deferred when it can be); anything else goes to X4's queue
//! as X4 queues it.
use x4::data::job_payload;
use x4::{Address, Ordering};

use super::c_api::{self, QueueFn};
use super::state::STATE;
use super::types::{AREA_SITE, SITES};
use super::{defer_resolve, jobs_apply, keys_compute};

/// The site whose job this is: its callback is the site's thunk and the payload {object, body, ...} carries an
/// object and the site's body (C's areaj_site_of; the payload read guarded).
fn site_find(callback: Address, payload: Address) -> Option<usize> {
    if callback.is_null() || payload.is_null() {
        return None;
    }
    let object = payload.read::<Address>()?;
    let body = payload.offset(job_payload::proposed::BODY).read::<Address>()?;
    if object.is_null() {
        return None;
    }
    (0..SITES).find(|&i| {
        c_api::site_installed(i) && callback == c_api::site_thunk(i) && body == c_api::site_body(i)
    })
}

/// One QueueJob call (C's areaj_queue_impl): X4's answer for a forwarded job, else 0.
pub fn request_filter(
    queue: Option<QueueFn>,
    tls: Address,
    mgr: Address,
    callback: Address,
    payload: Address,
    cat: u32,
    prio: u32,
) -> i32 {
    let site = if tls.is_null() { None } else { site_find(callback, payload) };
    let Some(site) = site else {
        STATE.forwarded.fetch_add(1, Ordering::SeqCst);
        return c_api::queue_call(queue, mgr, callback, payload, cat, prio);
    };
    // The area job off the simulation thread (request_defer); else, or in a save's window, at once.
    let mut key = 0;
    if site == AREA_SITE {
        let (deferred, request_key) = defer_resolve::request_defer(queue, mgr, callback, payload, cat, prio);
        key = request_key;
        if deferred {
            return 0;
        }
    }
    // A job that broke off has run in part: it is not queued a second time, only counted.
    let ran = if key != 0 {
        jobs_apply::job_run_inline(callback, payload, tls, key)
    } else {
        job_run_next(callback, payload, tls)
    };
    if ran {
        c_api::site_inlined_count(site);
    } else {
        STATE.failed.fetch_add(1, Ordering::SeqCst);
    }
    0
}

/// The job at once with the next key of the tick (C's areaj_run): true when it ran.
fn job_run_next(callback: Address, payload: Address, tls: Address) -> bool {
    if tls.is_null() {
        return false;
    }
    jobs_apply::job_run_inline(callback, payload, tls, keys_compute::key_compute().0)
}
