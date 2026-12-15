//! Track the current pass and publish long windows into the UI's single-reader ring.
use core::sync::atomic::Ordering::{Relaxed, SeqCst};

use x4::os;

use super::c_api;
use super::counts_record::reference;
use super::modules_find::module_of;
use super::state::STATE;
use super::types::*;

/// Encode each frame as a module code and relative offset, in innermost-first order.
pub fn encode(pcs: &[usize]) -> u32 {
    for (i, &pc) in pcs.iter().take(FRAMES).enumerate() {
        let index = module_of(pc);
        let (module, rva) = if index == UNKNOWN {
            (NO_MODULE, 0)
        } else {
            let relative = (pc - STATE.modules.at(index as usize).base) as u32;
            if index == STATE.x4.get() { (GAME, reference(relative)) } else { (index, relative) }
        };
        STATE.note_stack.set_at(i, (u64::from(module) << 32) | u64::from(rva));
    }
    pcs.len().min(FRAMES) as u32
}

/// Visit keys in ascending order so a tie leaves the smaller key first. Within a key the first
/// sample provides the stack, independent of the order in which the sort handles equal elements.
fn rank(peaks: &mut [Peak; 3], order: &mut [u32]) {
    let window = &STATE.window;
    for (i, item) in order.iter_mut().enumerate() {
        *item = i as u32;
    }
    let key_of = |index: u32| window.inner.at(index as usize);
    order.sort_unstable_by_key(|&index| (key_of(index), index));
    for group in order.chunk_by(|&a, &b| key_of(a) == key_of(b)) {
        let key = key_of(group[0]);
        if key == 0 {
            continue;
        }
        let count = group.len() as u32;
        if let Some(place) = peaks.iter().position(|p| count > p.count) {
            let first = group[0] as usize;
            peaks[place..].rotate_right(1);
            peaks[place] = Peak { key, count, depth: window.depth.at(first), stack: window.stack.at(first) };
        }
    }
}

/// Publish after every count and stack is in place. A slow consumer never blocks sampling.
fn publish(us: u64, n: usize) {
    let head = STATE.spike_head.load(Relaxed);
    let tail = STATE.spike_tail.compare_exchange(0, 0, SeqCst, SeqCst).unwrap_or_else(|v| v);
    if head.wrapping_sub(tail) >= RING as i64 {
        STATE.spike_dropped.bump();
        return;
    }
    let window = &STATE.window;
    let mut spike =
        Spike { tick: window.tick.get(), us, samples: n as u32, lost: window.lost.get(), ..Spike::EMPTY };
    for i in 0..n {
        let mask = window.seen.at(i);
        for (k, count) in spike.marks.iter_mut().enumerate() {
            *count += ((mask >> k) & 1) as u32;
        }
    }
    window.order.with_mut(|order| rank(&mut spike.peaks, &mut order[..n]));
    STATE.spikes.set_at(head as usize % RING, spike);
    STATE.spike_head.swap(head.wrapping_add(1), SeqCst);
}

/// Include one sampling period after the last observation, even in a one-sample window.
fn close(start: u64) {
    let window = &STATE.window;
    let frequency = os::performance_frequency() as u64;
    let us = if frequency == 0 {
        0
    } else {
        let ticks = window.last.get().wrapping_sub(start);
        (ticks.wrapping_mul(1_000_000) / frequency)
            .wrapping_add(u64::from(STATE.period_ms.get().wrapping_mul(1000)))
    };
    STATE.spike_windows.bump();
    let count = window.n.get();
    if us >= STATE.spike_us.get() && count != 0 {
        publish(us, count as usize);
    }
    window.start.set(0);
    window.n.set(0);
    window.lost.set(0);
}

/// Close an old pass before the first sample of the next one or the first idle observation.
pub fn note(step: bool, started: u64, now: u64, seen: u64, inner: u32) {
    if STATE.spike_us.get() == 0 {
        return;
    }
    let window = &STATE.window;
    let start = window.start.get();
    if start != 0 && (!step || started != start) {
        close(start);
    }
    if !step || started == 0 {
        return;
    }
    if window.start.get() == 0 {
        window.start.set(started);
        window.tick.set(c_api::issued());
    }
    let i = window.n.get() as usize;
    if i < SAMPLES {
        window.seen.set_at(i, seen);
        window.inner.set_at(i, inner);
        let depth = (STATE.note_depth.get() as usize).min(FRAMES);
        window.depth.set_at(i, depth as u8);
        for j in 0..depth {
            window.stack.set_at2(i, j, STATE.note_stack.at(j));
        }
        window.n.bump();
    } else {
        window.lost.bump();
    }
    window.last.set(now);
}
