//! One FFI trade event of a slot, in the probe's frame on every client, after the Lua half's authority check:
//! the arguments decoded, the slot's faction scope opened, X4's own function run through its trampoline inside
//! a guard, the scope closed.
use x4::guard::{self, Filter};
use x4::{Ordering, Row};

use super::c_api;
use super::calls_filter::forward;
use super::events_decode::length;
use super::events_encode::get32;
use super::scope_write::{scope_enter, scope_leave};
use super::state::STATE;
use super::types::{ARGS, PLAYER_SLOTS, REF};

/// Run the event `data[..n]` of slot `slot`, `what` says what ran (uitrade_run): 1 ran in the slot's faction scope.
/// 0 nothing ran, the same everywhere (subject gone, no faction); -1 stop (decode, mismatch, fault, scope changed).
pub fn run(slot: u32, data: &[u8], n: usize, what: &mut Row<'_>) -> i32 {
    let mut arguments = [0u64; ARGS];
    let mut runtime = 0u64;
    let mut float = 0.0f32;
    if !(1..=PLAYER_SLOTS).contains(&slot) || data.is_empty() || length(data, n) != n {
        what.append_text("decode");
        return -1;
    }
    let hook = u32::from(data[0]);
    let name = c_api::export_name(hook);
    let mut at = 1usize;
    for (i, &letter) in c_api::spec(hook).iter().enumerate().take(ARGS) {
        match letter {
            b'I' => {
                let resolved = c_api::resolve(&data[at..at + REF], &mut runtime);
                at += REF;
                if resolved < 0 {
                    what.append_text("ref_mismatch");
                    return -1;
                }
                if resolved == 0 {
                    STATE.counters.skipped.fetch_add(1, Ordering::SeqCst);
                    what.append_ctext(name).append_text(" gone");
                    return 0;
                }
                arguments[i] = runtime;
            }
            b'u' | b'i' => {
                arguments[i] = i64::from(get32(&data[at..]) as i32) as u64;
                at += 4;
            }
            b'b' => {
                arguments[i] = u64::from(data[at]);
                at += 1;
            }
            b'f' => {
                float = f32::from_bits(get32(&data[at..]));
                at += 4;
            }
            b's' | b'z' => {
                if letter == b'z' && data[at] == 0xff {
                    arguments[i] = 0;
                    at += 1;
                    continue;
                }
                let len = usize::from(data[at]);
                at += 1;
                let text = &data[at..at + len];
                STATE.run_strings.with_mut(|strings| {
                    strings[i][..len].copy_from_slice(text);
                    strings[i][len] = 0;
                });
                at += len;
                arguments[i] = c_api::run_string_address(i);
            }
            _ => {}
        }
    }
    let scope = scope_enter(slot);
    if scope < 0 {
        STATE.counters.skipped.fetch_add(1, Ordering::SeqCst);
        what.append_ctext(name).append_text(" no_faction");
        return 0;
    }
    let fault = guard::catch(Filter::AccessViolation, || {
        forward(hook, &arguments, float);
    })
    .is_err();
    let left = scope_leave();
    if fault {
        what.append_text("fault");
        return -1;
    }
    if !left {
        what.append_text("scope");
        return -1;
    }
    STATE.counters.runs.fetch_add(1, Ordering::SeqCst);
    what.append_ctext(name).append_text(if scope != 0 { " scope" } else { "" });
    1
}
