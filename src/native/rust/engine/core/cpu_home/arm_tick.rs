//! Tick, arm, restore (C's chome_tick, chome_arm, chome_restore).
use x4::{CText, os};

use super::c_api;
use super::list_look::look;
use super::policy::pick;
use super::processor_read::caches;
use super::sets_apply::{process, simulation};
use super::state::{SETS, STATE};
use super::types::{
    CACHES, Cache, InfoFn, MIN_CORES, OWN_MIN_CORES, PIDS, POLL_MS, PROCESSORS, SETS_BYTES, SetFn, shared,
};

/// "kernel32.dll" in UTF-16 with its terminating 0.
const KERNEL32: [u16; 13] = wide(b"kernel32.dll\0");
/// The shared list's name, "Local\x4mp-cpu-home-2", in UTF-16 with its terminating 0.
const LIST_NAME: [u16; 22] = wide(b"Local\\x4mp-cpu-home-2\0");

/// An ASCII name in UTF-16.
const fn wide<const N: usize>(name: &[u8; N]) -> [u16; N] {
    let mut out = [0u16; N];
    let mut i = 0;
    while i < N {
        out[i] = name[i] as u16;
        i += 1;
    }
    out
}

/// A kernel32 function by name.
fn kernel32<F: x4::facts::CFn>(name: &core::ffi::CStr) -> Option<F> {
    os::export(&KERNEL32, name).and_then(|entry| entry.as_c_fn::<F>())
}

/// The gate tick (main thread): a look each POLL_MS, or at a new 256-step turn in 'turns'.
pub fn tick() {
    if STATE.armed.get() == 0 {
        return;
    }
    let now = os::tick_count64();
    let turn = c_api::issued() >> 8;
    let turned = STATE.own.get() == 2 && STATE.turn.get() != turn;
    if !turned && now.wrapping_sub(STATE.polled.get()) < POLL_MS {
        return;
    }
    STATE.polled.set(now);
    STATE.turn.set(turn);
    look();
}

/// Stop with `stage` (arming refused).
fn refuse(stage: CText) -> bool {
    STATE.stage.set(stage);
    false
}

/// The system CPU sets into the state: each processor's set ID and every processor.
fn read_sets(length: u32) {
    // SYSTEM_CPU_SET_INFORMATION: Size +0, Type +4, Id +8, Group +0xc, LogicalProcessorIndex +0xe.
    STATE.all.set(0);
    STATE.id.fill(0);
    let sets = SETS.bytes_mut();
    let word = |at: usize| u32::from_le_bytes([sets[at], sets[at + 1], sets[at + 2], sets[at + 3]]);
    let mut o = 0usize;
    while o + 20 <= length as usize {
        let (size, kind, id) = (word(o), word(o + 4), word(o + 8));
        if size < 20 {
            break;
        }
        let lp = usize::from(sets[o + 14]);
        if kind == 0 && lp < PROCESSORS && id != 0 {
            STATE.id.set_at(lp, id);
            STATE.all.set(STATE.all.get() | 1u64 << lp);
        }
        o += size as usize;
    }
}

/// home: 0 off, 1 on, 2 'any'; own: 0 off, 1 on, 2 'turns'. True when armed (a role taken).
pub fn arm(home: i32, own: i32) -> bool {
    if STATE.armed.get() != 0 {
        return true;
    }
    if home == 0 && own == 0 {
        return refuse(CText::of(c"off"));
    }
    let info = kernel32::<InfoFn>(c"GetSystemCpuSetInformation");
    STATE.set.set(kernel32::<SetFn>(c"SetProcessDefaultCpuSets"));
    STATE.set_thread.set(kernel32::<SetFn>(c"SetThreadSelectedCpuSets"));
    let (Some(info), Some(_)) = (info, STATE.set.get()) else {
        return refuse(CText::of(c"api"));
    };
    if os::active_processor_groups() != 1 {
        return refuse(CText::of(c"groups"));
    }
    match os::process_affinity_mask(os::current_process()) {
        Some((process, system)) if process == system => {}
        _ => return refuse(CText::of(c"affinity")),
    }
    let mut found = [Cache::default(); CACHES];
    let mut n = 0usize;
    if !caches(&mut found, &mut n) {
        return refuse(CText::of(c"caches"));
    }
    let mut length = 0u32;
    if !c_api::cpu_set_information(info, SETS.as_ptr().cast(), SETS_BYTES as u32, &mut length) {
        return refuse(CText::of(c"cpu_sets"));
    }
    read_sets(length);
    STATE.home.set(Cache { mask: 0, bytes: 0 });
    STATE.home_cores.set(0);
    STATE.fast_cores.set(0);
    let best = if home != 0 {
        let (best, next) = pick(&found[..n], home == 2);
        if let Some(next) = next {
            STATE.next_bytes.set(next);
        }
        best
    } else {
        -1
    };
    let count = STATE.core_count.get() as usize;
    let cores = STATE.cores.get();
    let all = STATE.all.get();
    if best >= 0 {
        let large = found[best as usize];
        let home_cores = cores[..count].iter().filter(|core| core.mask & large.mask != 0).count() as u32;
        STATE.home_cores.set(home_cores);
        if home_cores >= MIN_CORES && large.mask & !all == 0 && all & !large.mask != 0 {
            STATE.home.set(large);
        }
    }
    let top = cores[..count].iter().map(|core| core.speed).max().unwrap_or(0);
    STATE.fast_cores.set(cores[..count].iter().filter(|core| core.speed == top).count() as u32);
    if STATE.home.get().mask == 0 && (own == 0 || STATE.fast_cores.get() < OWN_MIN_CORES) {
        let stage = if n < 2 {
            c"one_cache"
        } else if best < 0 {
            c"equal_caches"
        } else {
            c"few_cores"
        };
        return refuse(CText::of(stage));
    }
    // Both the mapping and its view live as long as this process.
    let mapping = os::file_mapping_create(shared::BYTES as u32, &LIST_NAME);
    let view = mapping.and_then(|mapping| os::map_view(mapping, shared::BYTES));
    let Some(view) = view else {
        if let Some(mapping) = mapping {
            mapping.close();
        }
        return refuse(CText::of(c"list"));
    };
    STATE.list.set(view);
    STATE.own.set(own);
    STATE.armed.set(1);
    STATE.stage.set(CText::of(c"armed"));
    STATE.polled.set(os::tick_count64());
    look();
    STATE.role_now.get() != -2
}

/// At the stop: out of the list, the simulation thread and the process back to every processor.
pub fn restore() {
    if STATE.armed.get() == 0 {
        return;
    }
    STATE.armed.set(0);
    let me = os::process_id() as i32;
    for i in 0..PIDS {
        STATE.list.get().offset(shared::PID + 4 * i).compare_exchange_i32(me, 0);
    }
    simulation(STATE.all.get(), 0);
    process(STATE.all.get());
    STATE.role_now.set(-2);
    STATE.core_now.set(0);
    STATE.base_now.set(0);
    STATE.stage.set(CText::of(c"restored"));
}
