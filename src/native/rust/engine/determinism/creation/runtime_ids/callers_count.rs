//! The caller table (RUNTIME_IDS_CALLER): one entry per (phase, thread class, route, X4 return addresses[, cue]),
//! counted; a key's low 32 bits are the key= of the caller and tick rows.
use x4::Ordering;
use x4::c::c_char;

use super::c_api;
use super::state::STATE;
use super::types::{CALLERS, CUE, FRAMES};

/// The bit a cue character's place starts at in the key's mix.
const CUE_PLACE_SHIFT: u32 = 40;

/// A caller's key (C's rid_caller_hash); `cue` is the name's bytes before its NUL, at most CUE.
pub fn caller_hash(frames: &[u32; FRAMES], phase: u32, thread: u32, route: u32, cue: Option<&[u8]>) -> u64 {
    let mut hash =
        c_api::lockstep_mix((u64::from(phase) << 16) | (u64::from(route) << 8) | u64::from(thread));
    for &frame in frames {
        hash = c_api::lockstep_mix(hash ^ u64::from(frame));
    }
    if let Some(cue) = cue {
        for (i, &byte) in cue.iter().take(CUE).enumerate() {
            hash = c_api::lockstep_mix(hash ^ u64::from(byte) ^ (((i + 1) as u64) << CUE_PLACE_SHIFT));
        }
    }
    hash
}

/// Count one allocation under its key; a full half of the table counts an overflow (C's rid_caller_add_cue).
pub fn caller_add(frames: &[u32; FRAMES], phase: u32, thread: u32, route: u32, cue: Option<&[u8]>) {
    let hash = caller_hash(frames, phase, thread, route, cue);
    let done = STATE.callers_lock.with_exclusive(|| {
        let mut at = hash as usize & (CALLERS - 1);
        for _ in 0..CALLERS {
            let c = &STATE.callers[at];
            if c.count.get() == 0 {
                if STATE.caller_count.get() as usize >= CALLERS / 2 {
                    break;
                }
                c.hash.set(hash);
                c.phase.set(phase as u8);
                c.thread.set(thread as u8);
                c.route.set(route as u8);
                c.frames.set(*frames);
                c.count.set(1);
                STATE.caller_count.set(STATE.caller_count.get() + 1);
                let mut name = c.cue.get();
                name[0] = 0;
                if let Some(cue) = cue {
                    // strncpy of CUE - 1 bytes: the name, then zeros; the last byte always 0.
                    name = [0; CUE];
                    for (to, &byte) in name.iter_mut().zip(cue.iter().take(CUE - 1)) {
                        *to = byte as c_char;
                    }
                }
                c.cue.set(name);
                return true;
            }
            if c.hash.get() == hash {
                c.count.set(c.count.get() + 1);
                return true;
            }
            at = (at + 1) & (CALLERS - 1);
        }
        false
    });
    if !done {
        STATE.caller_overflow.fetch_add(1, Ordering::SeqCst);
    }
}

/// Count an allocation with these frames (the first FRAMES, zero-padded) and answer its key (C's
/// rid_note_caller_cue).
pub fn note_caller(frames: &[u32], route: u32, thread: u32, cue: Option<&[u8]>) -> u64 {
    let mut row = [0u32; FRAMES];
    let n = frames.len().min(FRAMES);
    row[..n].copy_from_slice(&frames[..n]);
    caller_add(&row, u32::from(STATE.sealed.get() != 0), thread, route, cue);
    caller_hash(&row, u32::from(STATE.sealed.get() != 0), thread, route, cue)
}
