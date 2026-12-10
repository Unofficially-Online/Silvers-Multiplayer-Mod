//! A sample's look at every thread: the STEP_HANG_THREADS line and a STEP_HANG_THREAD line per chosen thread
//! (lines.h's swatch_threads_sample).
use x4::{Ordering, Row, os};

use super::c_api;
use super::figures_compute::{ms, plus};
use super::state::STATE;
use super::types::{
    CPU_LIST, Delta, EXTRA, KERNEL_PCT, LINE_BYTES, LOADERS, PERIOD_MS, THREADS, TOP, ThreadTable,
    ThreadTimes, Watched,
};

/// A thread's description in a STEP_HANG_THREAD line (C's char name[48]).
const NAME_BYTES: usize = 48;
/// A thread's start in a STEP_HANG_THREAD line (C's char start[96]).
const START_BYTES: usize = 96;
/// The cpu list (C's char cpu[SWATCH_CPU_LIST * 40]).
const CPU_BYTES: usize = CPU_LIST * 40;
/// The asset loader's queues text (C's char loader[512]).
const LOADER_BYTES: usize = 512;
/// The threads a sample names at most (C's why[] and pick[]).
const PICKS: usize = TOP + EXTRA + LOADERS;

/// A thread's entry in a look, None when it was not there (swatch_tfind).
fn find(table: &ThreadTable, id: u32) -> Option<ThreadTimes> {
    (0..table.n.get() as usize).map(|i| table.t.at(i)).find(|entry| entry.id == id)
}

/// Each thread of this look with its growth since the last look (none without a base): the count (C's d[]).
fn deltas_compute(based: bool) -> usize {
    let looks = &STATE.looks;
    let mut n = 0;
    looks.deltas.with_mut(|d| {
        for i in 0..looks.now.n.get() as usize {
            let t = looks.now.t.at(i);
            let b = if based { find(&looks.last, t.id) } else { None };
            d[n] = Delta {
                id: t.id,
                kernel: plus(t.kernel, b.map_or(0, |b| b.kernel)),
                user: plus(t.user, b.map_or(0, |b| b.user)),
                switches: t.switches.wrapping_sub(b.map_or(0, |b| b.switches)),
                state: t.state,
                wait: t.wait,
            };
            n += 1;
        }
        if !based {
            for delta in d.iter_mut().take(n) {
                // no base: no deltas, the loader only
                delta.kernel = 0;
                delta.user = 0;
                delta.switches = 0;
            }
        }
    });
    n
}

/// The busiest thread (kernel + user) not yet taken; None when none had CPU.
fn busiest(d: &[Delta], taken: &[bool; THREADS]) -> Option<usize> {
    let mut best: Option<usize> = None;
    for (i, delta) in d.iter().enumerate() {
        let cpu = delta.kernel.wrapping_add(delta.user);
        if !taken[i] && cpu != 0 && best.is_none_or(|b| cpu > d[b].kernel.wrapping_add(d[b].user)) {
            best = Some(i);
        }
    }
    best
}

/// The cpu list "id:kernel_ms+user_ms,..." of the busiest threads into `cpu`: true when one fits at least.
fn cpu_list_write(d: &[Delta], cpu: &mut [u8; CPU_BYTES]) -> bool {
    let mut listed = [false; THREADS];
    let mut used = 0usize;
    let mut row = Row::begin(cpu);
    for _ in 0..CPU_LIST {
        let Some(best) = busiest(d, &listed) else {
            break;
        };
        listed[best] = true;
        // one snprintf at cpu + used: a piece that does not fit stays cut in the buffer, as C's does
        if used != 0 {
            row.append_text(",");
        }
        row.append_uint(d[best].id);
        row.append_text(":");
        row.append_u64(d[best].kernel / 10000);
        row.append_text("+");
        row.append_u64(d[best].user / 10000);
        let more = row.len() - used;
        if more >= CPU_BYTES - used {
            break;
        }
        used += more;
    }
    used != 0
}

/// The threads a sample names: most CPU, then much kernel time, then the loaders; never the main, UI or watch
/// thread. Each with its reason; the count.
fn threads_choose(
    d: &[Delta],
    interval_ms: u64,
    pick: &mut [usize; PICKS],
    why: &mut [&str; PICKS],
) -> usize {
    let mut chosen = [false; THREADS];
    let mut picked = 0;
    let me = os::thread_id();
    let (main, ui) = (c_api::main_thread(), c_api::ui_thread());
    for (i, delta) in d.iter().enumerate() {
        if delta.id == main || delta.id == ui || delta.id == me {
            chosen[i] = true;
        }
    }
    // a look too soon after the base (a late poll): the loaders only
    let picks = interval_ms >= u64::from(PERIOD_MS);
    for _ in 0..TOP {
        if !picks {
            break;
        }
        let Some(best) = busiest(d, &chosen) else {
            break;
        };
        chosen[best] = true;
        why[picked] = "cpu";
        pick[picked] = best;
        picked += 1;
    }
    let kernel_floor = interval_ms.wrapping_mul(10000).wrapping_mul(KERNEL_PCT) / 100;
    for _ in 0..EXTRA {
        if !(picks && kernel_floor != 0) {
            break;
        }
        let mut best: Option<usize> = None;
        for (i, delta) in d.iter().enumerate() {
            if !chosen[i] && delta.kernel >= kernel_floor && best.is_none_or(|b| delta.kernel > d[b].kernel) {
                best = Some(i);
            }
        }
        let Some(best) = best else {
            break;
        };
        chosen[best] = true;
        why[picked] = "kernel";
        pick[picked] = best;
        picked += 1;
    }
    let loaders = &STATE.looks;
    for l in 0..loaders.loader_count.get() as usize {
        for (i, delta) in d.iter().enumerate() {
            if !chosen[i] && delta.id == loaders.loader_ids.at(l) {
                chosen[i] = true;
                why[picked] = "loader";
                pick[picked] = i;
                picked += 1;
            }
        }
    }
    picked
}

/// One thread line into the crash note when it fits the line buffer, counted.
fn thread_line_write(build: impl FnOnce(&mut Row<'_>)) {
    STATE.buffers.thread_line.with_mut(|line| {
        let mut row = Row::begin(line);
        build(&mut row);
        let len = row.length();
        if len > 0 && (len as usize) < LINE_BYTES {
            c_api::crash_note_write(line, len);
            STATE.counts.thread_lines.fetch_add(1, Ordering::SeqCst);
        }
    });
}

/// The STEP_HANG_THREAD line of one chosen thread: its name, start and stack, opened for this line only.
fn chosen_write(tick: u64, sample: u32, why: &str, delta: &Delta) {
    let t = Watched::new();
    let mut name = [0u8; NAME_BYTES];
    let mut start = [0u8; START_BYTES];
    let open = c_api::follow(&t, delta.id);
    let handle = if open { t.handle.get() } else { None };
    c_api::thread_name_write(handle, &mut name);
    c_api::thread_start_write(handle, &mut start);
    STATE.buffers.stack.with_mut(|stack| {
        if open {
            c_api::stack_of_write(&t, stack);
        } else {
            Row::begin(stack).append_text("none");
        }
        if let Some(handle) = t.handle.get() {
            handle.close();
        }
        thread_line_write(|row| {
            row.append_text("[X4LAN] NATIVE_GATE STEP_HANG_THREAD tick=");
            row.append_u64(tick);
            row.append_text(" sample=");
            row.append_uint(sample);
            row.append_text(" why=");
            row.append_text(why);
            row.append_text(" id=");
            row.append_uint(delta.id);
            row.append_text(" name=");
            row.append_chars(&name);
            row.append_text(" start=");
            row.append_chars(&start);
            row.append_text(" kernel_ms=+");
            row.append_u64(delta.kernel / 10000);
            row.append_text(" user_ms=+");
            row.append_u64(delta.user / 10000);
            row.append_text(" switches=+");
            row.append_uint(delta.switches);
            row.append_text(" state=");
            row.append_uint(delta.state);
            row.append_text(" wait=");
            row.append_uint(delta.wait);
            row.append_text(" stack=");
            if stack[0] != 0 {
                row.append_chars(stack);
            } else {
                row.append_text("-");
            }
            row.append_text("\r\n");
        });
    });
}

/// This look becomes the next one's base (C's memcpy(&swatch_tlast, &swatch_tnow) and swatch_tlast_set = 1).
fn look_keep() {
    let looks = &STATE.looks;
    looks.now.t.with_mut(|now| looks.last.t.with_mut(|last| last.copy_from_slice(now)));
    looks.last.n.set(looks.now.n.get());
    looks.last.hard_faults.set(looks.now.hard_faults.get());
    looks.last.at.set(looks.now.at.get());
    looks.last_set.set(1);
}

/// The STEP_HANG_THREADS line and a STEP_HANG_THREAD line per chosen thread for sample `sample`; then this look
/// is the next one's base (swatch_threads_sample).
pub fn sample(tick: u64, sample: u32) {
    if !c_api::look_now_take() {
        return;
    }
    let looks = &STATE.looks;
    let based = looks.last_set.get() != 0;
    let interval_ms = if based { ms(looks.last.at.get(), looks.now.at.get()) } else { 0 };
    let n = deltas_compute(based);
    let mut cpu = [0u8; CPU_BYTES];
    let listed = looks.deltas.with_mut(|d| cpu_list_write(&d[..n], &mut cpu));
    let mut loader = [0u8; LOADER_BYTES];
    if c_api::hang_text_write(&mut loader) == 0 {
        Row::begin(&mut loader).append_text("queues=-");
    }
    let hard_faults = if based { plus(looks.now.hard_faults.get(), looks.last.hard_faults.get()) } else { 0 };
    thread_line_write(|row| {
        row.append_text("[X4LAN] NATIVE_GATE STEP_HANG_THREADS tick=");
        row.append_u64(tick);
        row.append_text(" sample=");
        row.append_uint(sample);
        row.append_text(" interval_ms=");
        row.append_u64(interval_ms);
        row.append_text(" threads=");
        row.append_uint(looks.now.n.get());
        row.append_text(" hard_faults=+");
        row.append_u64(hard_faults);
        row.append_text(" cpu=");
        if listed {
            row.append_chars(&cpu);
        } else {
            row.append_text("-");
        }
        row.append_text(" ");
        row.append_chars(&loader);
        row.append_text("\r\n");
    });
    let mut pick = [0usize; PICKS];
    let mut why = [""; PICKS];
    let picked = looks.deltas.with_mut(|d| threads_choose(&d[..n], interval_ms, &mut pick, &mut why));
    for (&i, &reason) in pick.iter().zip(why.iter()).take(picked) {
        let delta = looks.deltas.at(i);
        chosen_write(tick, sample, reason, &delta);
    }
    look_keep();
}
