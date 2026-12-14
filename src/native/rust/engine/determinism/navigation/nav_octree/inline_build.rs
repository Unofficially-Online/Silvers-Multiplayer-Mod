//! Main-thread builds for due requests and for agreed indices still missing during replay.
use x4::data::nav_octree_cache;
use x4::{Address, os};

use super::state::STATE;
use super::types::{Candidate, Context, DUE_MAX, NOCT_RECORDS, NOOP, REQUESTED};
use super::{c_api as c, order_compute, records_apply, requests_read};

/// Deadline builds postpone a failed request. Replay counts the missing result and still times it.
#[derive(Clone, Copy)]
enum Pass {
    /// The current deadline tick determines the next attempt.
    Deadline(u64),
    /// One catch-up pass before publishing agreed requests.
    Replay,
}

impl Candidate {
    /// The worker may have completed the request, or an invalidation may have replaced it.
    fn requested(self) -> bool {
        records_apply::find(self.key).is_some_and(|slot| {
            let record = slot.get();
            record.generation == self.generation && record.state == REQUESTED
        })
    }

    /// Publish a build context to this thread's creation and root lookup hooks.
    fn start(self) -> bool {
        if !self.requested() {
            return false;
        }
        c::context.set(Context {
            key: self.key,
            generation: self.generation,
            serial: c::serial(),
            pop_serial: c::serial(),
            has: 1,
            valid: 1,
            ..Context::default()
        });
        true
    }

    /// Update only the generation checked at entry, respecting changes by the creation hook.
    fn record(self, pass: Pass, built: bool, micros: u64) {
        let Some(slot) = records_apply::find(self.key) else {
            return;
        };
        let mut item = slot.get();
        if item.generation != self.generation {
            return;
        }
        if let Pass::Deadline(tick) = pass
            && !built
        {
            item.due = tick.wrapping_add(1);
            slot.set(item);
            c::add_postponed();
            return;
        }
        if item.state == REQUESTED {
            if built {
                item.state = NOOP;
                item.octree = c::context.get().existing;
            } else {
                c::add_replay_unbuilt();
            }
        }
        item.micros = micros;
        item.inlined = 1;
        slot.set(item);
    }

    /// Count every attempt even when its record disappeared during the build.
    fn finish(self, pass: Pass, built: bool, micros: u64) {
        self.record(pass, built, micros);
        match pass {
            Pass::Deadline(_) => {
                c::add_inline();
                c::add_inline_us(micros);
                if micros > c::max_inline_us() {
                    c::set_max_inline_us(micros);
                }
            }
            Pass::Replay => {
                c::add_replay_inline();
                c::add_replay_us(micros);
            }
        }
        c::context.modify(|ctx| ctx.valid = 0);
    }

    /// Hold the cache's build lock through the native call, dropping our own lock around it.
    fn build(self, pass: Pass, cache: Address, build: Option<c::Build>) {
        let serial = cache.offset(nav_octree_cache::proposed::BUILD_LOCK);
        x4::sync::X4Lock::at(serial).plain(|| {
            if c::locked(|| self.start()) {
                let from = os::performance_counter();
                let built = c::build_key(build, cache, self.key);
                let to = os::performance_counter();
                let micros = requests_read::micros(from, to, os::performance_frequency());
                c::locked(|| self.finish(pass, built, micros));
            }
        });
    }
}

/// Select the first batch in record table order while the cache is stable.
fn due(tick: u64) -> usize {
    let mut count = 0;
    for i in 0..NOCT_RECORDS {
        let item = c::entry(&c::records, i).get();
        if item.state == REQUESTED && item.due <= tick {
            STATE.due.set_at(count, Candidate { key: item.key, generation: item.generation });
            count += 1;
            if count == DUE_MAX {
                break;
            }
        }
    }
    count
}

/// A full batch may leave more due work. A short batch ends the scan.
pub fn deadline(cache: Address, build: Option<c::Build>, tick: u64) {
    loop {
        let count = c::locked(|| due(tick));
        for i in 0..count {
            STATE.due.at(i).build(Pass::Deadline(tick), cache, build);
        }
        if count < DUE_MAX {
            break;
        }
    }
}

/// Select missing agreed requests in index order, leaving already shown entries alone.
fn missing() -> usize {
    let mut count = 0;
    for index in c::shown_index()..c::next_index.get() {
        let item = order_compute::at(index).get();
        if item.agreed == 0 || item.shown != 0 {
            continue;
        }
        let candidate = Candidate { key: item.key, generation: item.generation };
        if candidate.requested() {
            STATE.replay.set_at(count, candidate);
            count += 1;
            if count == DUE_MAX {
                break;
            }
        }
    }
    count
}

/// Catch up at most one batch before publishing agreed indices.
pub fn replay(cache: Address, build: Option<c::Build>) {
    let count = c::locked(missing);
    for i in 0..count {
        STATE.replay.at(i).build(Pass::Replay, cache, build);
    }
}
