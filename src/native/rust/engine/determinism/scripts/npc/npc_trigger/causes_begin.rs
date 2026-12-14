//! Causes: each interrupt of a fixture actor becomes a cause row, keyed by tick, actor, script, position, range,
//! event and mode; a key seen again in the same tick is ambiguous, arguments other than zero are refused, and the
//! interrupt row gets the cause key, occurrence and status (C's npc_trigger_irq_begin).
use super::c_api::{self, IrqRecord};
use super::keys_compute::{fixture_actor, fold_all, same_text, text_copy, text_hash};
use super::state::STATE;
use super::types::{
    ACTOR, AMBIGUOUS, CANDIDATE, CAUSE_KEYS, CAUSE_LIMIT, CAUSE_SEED, Cause, CauseKey, OPTION_NPC_DIAG,
    OVERFLOW, PARAMETER, UNREADABLE,
};

/// A fixture interrupt starts at `irq` (scripts/interrupt.h): its cause row, and its trigger fields.
pub fn irq_begin(irq: *mut IrqRecord) {
    if c_api::boot_options() & OPTION_NPC_DIAG == 0 {
        return;
    }
    c_api::irq_set_status(irq, UNREADABLE);
    let index = STATE.cause_count.get() as usize;
    if index == CAUSE_LIMIT {
        c_api::failure_bump();
        return;
    }
    STATE.cause_count.set(STATE.cause_count.get() + 1);
    STATE.cause_calls.set(STATE.cause_calls.get() + 1);
    let view = c_api::irq_read(irq);
    let script = c_api::irq_script(irq);
    let mut s = Cause::ZERO;
    s.tick = view.tick;
    s.irq = view.ordinal;
    s.actor = fixture_actor(view.actor);
    s.script = text_hash(script);
    s.pc = view.pc;
    s.begin = view.begin;
    s.end = view.end;
    s.event = view.event;
    s.mode = view.mode;
    s.status = if s.actor == 0 {
        ACTOR
    } else if script.first().is_none_or(|&byte| byte == 0) || view.kind != 1 {
        UNREADABLE
    } else {
        CANDIDATE
    };
    // Arguments other than zero would need a pinned decoding of their own.
    if s.status == CANDIDATE && view.arguments {
        s.status = PARAMETER;
    }
    if s.status == CANDIDATE {
        key_count(&mut s, script);
    }
    STATE.causes.set_at(index, s);
    c_api::irq_set_trigger(irq, s.key, s.occurrence, s.status);
}

/// The candidate's key, and its occurrence among this tick's causes (a new slot by open addressing from the key;
/// a slot of the same key but another cause, or no free slot: overflow).
fn key_count(s: &mut Cause, script: &[u8]) {
    let key = fold_all(
        CAUSE_SEED,
        &[s.tick, s.actor, s.script, s.pc, s.begin, s.end, u64::from(s.event), u64::from(s.mode)],
    );
    s.key = key;
    if STATE.cause_key_tick.get() != s.tick {
        STATE.cause_key_tick.set(s.tick);
        STATE.cause_keys.fill(CauseKey::ZERO);
    }
    let first = (key % CAUSE_KEYS as u64) as usize;
    let mut taken = None;
    for i in 0..CAUSE_KEYS {
        let at = (first + i) % CAUSE_KEYS;
        let mut candidate = STATE.cause_keys.at(at);
        if candidate.calls == 0 {
            candidate.cause = *s;
            text_copy(&mut candidate.script, script);
            taken = Some((at, candidate));
            break;
        }
        if candidate.cause.key == key {
            if same_cause(&candidate, s, script) {
                taken = Some((at, candidate));
            }
            break;
        }
    }
    match taken {
        None => {
            s.status = OVERFLOW;
            c_api::failure_bump();
        }
        Some((at, mut entry)) => {
            entry.calls += 1;
            s.occurrence = entry.calls;
            STATE.cause_keys.set_at(at, entry);
            if s.occurrence > 1 {
                s.status = AMBIGUOUS;
            }
        }
    }
}

/// The slot holds this very cause: every keyed field and the script's text (C's npc_cause_same).
fn same_cause(slot: &CauseKey, s: &Cause, script: &[u8]) -> bool {
    let a = &slot.cause;
    a.actor == s.actor
        && a.tick == s.tick
        && a.script == s.script
        && a.pc == s.pc
        && a.begin == s.begin
        && a.end == s.end
        && a.event == s.event
        && a.mode == s.mode
        && same_text(&slot.script, script)
}
