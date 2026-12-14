//! Pass one gather from the cache worker to the matching join. Only a pending request can be reclaimed.
use x4::c::Opaque;
use x4::thread::WAIT_SIGNALLED;
use x4::{Address, os};

use super::types::{AGREE_CAP, BACKGROUND, DONE, IDLE, PENDING, POLL_MS, RUNNING, SNAPSHOT, WATCH_JOIN};
use super::{c_api as c, cost_estimate, geometry_note, snapshot_hash, timing, worker_gate};

/// Native gather arguments. The worker keeps the five buffers live while the join serves them.
#[derive(Clone, Copy)]
pub struct Gather {
    /// Object whose geometry is gathered.
    pub object: Opaque,
    /// Output vector of gathered parts.
    pub list: Opaque,
    /// Bounds of the complete gather.
    pub bounds: Opaque,
    /// Optional output vector of obstacles.
    pub obstacles: Opaque,
    /// Navigation configuration for this gather.
    pub config: Opaque,
}

impl Gather {
    /// Call through the same callback that the tests replace.
    fn run(self) {
        c::collect(self.object, self.list, self.bounds, self.obstacles, self.config);
    }

    /// Publish the arguments under the lock before waking the join.
    fn post(self) -> bool {
        if c::active.get() == 0
            || !worker_gate::gated()
            || c::joining.get() == 0
            || c::take.get() != c::join_tick.get()
            || c::failure_count() != 0
            || c::queue_state() != IDLE
        {
            return false;
        }
        c::set_queue_object(self.object);
        c::set_queue_list(self.list);
        c::set_queue_bounds(self.bounds);
        c::set_queue_obstacles(self.obstacles);
        c::set_queue_config(self.config);
        c::set_queue(PENDING);
        true
    }

    /// If a stop opened the gate, run locally unless the join already claimed the gather.
    fn delegate(self) -> bool {
        if c::pose_sim.get() == 0 || c::lock_ready() == 0 || c::wake().is_none() || c::done().is_none() {
            return false;
        }
        if !c::locked(|| self.post()) {
            return false;
        }
        if let Some(wake) = c::wake() {
            wake.set();
        }
        loop {
            if c::done().is_some_and(|event| event.wait(POLL_MS) == WAIT_SIGNALLED)
                && c::queue_state() == DONE
            {
                c::set_queue(IDLE);
                return true;
            }
            if c::locked(reclaim) {
                return false;
            }
        }
    }

    /// Use simulation poses only on the join thread, even when the worker has to gather locally.
    fn collect(self, watch: bool) {
        if c::pose_sim.get() != 0 && c::lock_ready() != 0 && c::active.get() != 0 {
            if watch {
                c::set_watch_thread(WATCH_JOIN);
            }
            if self.delegate() {
                return;
            }
            c::gathers_native.set(c::gathers_native.get().wrapping_add(1));
        }
        if watch {
            c::set_watch_thread(os::thread_id());
        }
        self.run();
    }

    /// Time the complete gather, including diagnostic rows. Estimate and hash before locking.
    pub fn take(self) {
        let start = os::performance_counter();
        let watch =
            c::watch_on.get() != 0 && c::lock_ready() != 0 && c::active.get() != 0 && c::has_geometries();
        if watch {
            c::owner_count.set(0);
            c::clear_parts();
            c::set_watch_list(self.list);
        }
        self.collect(watch);
        let list = Address::new(self.list.value());
        if watch {
            c::set_watch_thread(0);
            geometry_note::record(list);
            c::set_watch_list(Opaque::NULL);
        }
        if c::lock_ready() == 0 || c::active.get() == 0 {
            return;
        }
        c::gather_us.set(timing::since(start));
        c::gather_end.set(os::performance_counter());
        if !list.is_null() && !self.bounds.is_null() && !self.config.is_null() {
            let bounds = Address::new(self.bounds.value());
            cost_estimate::estimate(list, bounds, Address::new(self.config.value()));
            c::snap.set(snapshot_hash::hash(list, bounds, Address::new(self.obstacles.value())));
        }
        c::locked(finish);
    }
}

/// A failed join may leave a running request. Its owner must finish it.
fn reclaim() -> bool {
    (c::joining.get() == 0 || c::failure_count() != 0 || worker_gate::stopping(c::build_cache.get()))
        && c::claim_queue(IDLE) == PENDING
}

/// Claim before reading arguments, and clear the pose thread before signalling completion.
pub fn serve() -> bool {
    if c::done().is_none() || c::claim_queue(RUNNING) != PENDING {
        return false;
    }
    c::set_gather_thread(os::thread_id());
    if c::watch_thread() == WATCH_JOIN {
        c::set_watch_thread(os::thread_id());
    }
    Gather {
        object: c::queue_object(),
        list: c::queue_list(),
        bounds: c::queue_bounds(),
        obstacles: c::queue_obstacles(),
        config: c::queue_config(),
    }
    .run();
    c::set_gather_thread(0);
    c::gathers.set(c::gathers.get().wrapping_add(1));
    c::set_queue(DONE);
    if let Some(done) = c::done() {
        done.set();
    }
    true
}

/// Mark the snapshot and open the background phase. Agreement can shorten a nonzero delay.
fn finish() {
    let elapsed = c::gather_us.get();
    c::gather_total_us.set(c::gather_total_us.get().wrapping_add(elapsed));
    if elapsed > c::max_gather_us.get() {
        c::max_gather_us.set(elapsed);
    }
    if c::background.get() == 0 || c::thread_state.get() != SNAPSHOT {
        return;
    }
    let delay = cost_estimate::delay();
    c::delay.set(delay);
    c::release_tick.set(c::take.get().wrapping_add(delay));
    c::snapped.set(1);
    if delay > c::max_k.get() {
        c::max_k.set(delay);
    }
    if c::agreed.get() != 0 && delay != 0 {
        c::release_tick.set(c::take.get().wrapping_add(delay.max(AGREE_CAP)));
        c::ag_take.set(c::take.get());
    }
    if delay == 0 {
        c::async_inline.set(c::async_inline.get().wrapping_add(1));
    }
    c::thread_state.set(BACKGROUND);
}
