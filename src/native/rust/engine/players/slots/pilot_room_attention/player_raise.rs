//! Seated guests can sit outside the room's child list. Run the same propagation as a normal connection
//! in the owning slot and remember each answer until attention drops again.
use core::ffi::c_void;

use x4::guard::{self, Filter};
use x4::{Address, CText, Ordering, data};

use super::c_api::{self, PLAYER_SLOTS};
use super::holder_find;
use super::room_raise;
use super::state::STATE;
use super::x4_needs::{CONTEXT_LEVEL, OWN, STACK};

/// An unreadable level must never trigger a raise.
pub fn level(component: Address) -> i32 {
    if component.is_null() {
        return -1;
    }
    component.offset(data::component::ATTENTION.offset).read::<i32>().unwrap_or(-1)
}

/// The active context's level and wake mask are meaningful only together.
fn context(computer: Address) -> Option<(i32, i32)> {
    if computer.is_null() {
        return None;
    }
    let stack = computer.offset(STACK).read::<Address>()?;
    if stack.is_null() {
        return None;
    }
    let top = stack.offset(data::ai_call_stack_context::OWNER).read::<Address>()?;
    if top.is_null() {
        return None;
    }
    let selected = top.offset(CONTEXT_LEVEL).read::<i32>()?;
    let wake = top.offset(data::ai_script_context::WAKE_MASK).read::<i32>()?;
    Some((selected, wake))
}

/// Sample in the same order for the reference player and every guest, even when unseated.
fn watch(k: usize, player: Address, parent: Address, computer: Address) {
    let mut seen = [level(player), level(parent), level(computer), -1, -1];
    STATE.seen.set_at(k, seen);
    STATE.seen_mask.set(STATE.seen_mask.get() | (1 << k));
    if let Some((selected, wake)) = context(computer) {
        seen[3] = selected;
        seen[4] = wake;
        STATE.seen.set_at(k, seen);
    }
}

/// Slot 702 or the test stand-in. A bad method address is a fault in the guarded pass.
fn own(component: Address) -> Option<bool> {
    let call = match STATE.own_override.get() {
        Some(call) => call,
        None => {
            let table = component.read::<Address>()?;
            let entry = table.offset(OWN).read::<Address>()?;
            entry.as_c_fn::<extern "C" fn(*mut c_void) -> u8>()?
        }
    };
    Some(call(component.as_c().cast()) != 0)
}

/// The engine can recompute attention only for a live component.
fn live(component: Address) -> bool {
    component.offset(data::component::IN_UNIVERSE.offset).read::<u8>().unwrap_or(0) != 0
}

/// A child outside the room tree takes its parent's level directly.
fn target(recompute: bool, parent: i32) -> i32 {
    if recompute { 1 } else { parent }
}

/// Propagate to the computer only when the player's update left it behind.
fn propagate(k: u32, set: c_api::SetFn, parent: i32) -> Option<()> {
    let player = c_api::slot_player(k);
    let active = live(player);
    set(player.as_c().cast(), target(active, parent));
    if !active {
        STATE.notlive.fetch_add(1, Ordering::SeqCst);
    }
    let current = level(c_api::slot_player(k));
    let computer = c_api::computer_of(c_api::slot_player(k));
    let below = level(computer);
    if !computer.is_null() && current > 0 && below >= 0 && below < current {
        let compute = own(computer)? && live(computer);
        set(computer.as_c().cast(), target(compute, current));
        STATE.children.fetch_add(1, Ordering::SeqCst);
    }
    Some(())
}

/// Always close an entered scope, including after a fault. Only a completed pass updates the answers.
fn raise(k: u32, parent: i32) {
    let set = room_raise::setter();
    let enter = STATE.enter_override.get();
    if enter.map_or_else(|| c_api::slot_enter(k), |call| call(k)) == 0 {
        STATE.refused.fetch_add(1, Ordering::SeqCst);
        return;
    }
    let result = guard::catch(Filter::AccessViolation, || propagate(k, set, parent));
    let leave = STATE.leave_override.get();
    if leave.map_or_else(|| c_api::slot_leave(k), |call| call(k)) == 0 {
        c_api::async_fail(CText::of(c"player_attention_leave"));
    }
    if !matches!(result, Ok(Some(()))) {
        STATE.faults.fetch_add(1, Ordering::SeqCst);
        c_api::async_fail(CText::of(c"player_attention_fault"));
        return;
    }
    STATE.runs.fetch_add(1, Ordering::SeqCst);
    let got = level(c_api::slot_player(k));
    STATE.got.set_at(k as usize, got);
    let child = level(c_api::computer_of(c_api::slot_player(k)));
    STATE.cgot.set_at(k as usize, child.max(0));
    if got < parent {
        STATE.still.fetch_add(1, Ordering::SeqCst);
    }
}

/// Repeated calls at a level the engine already chose cannot improve it.
fn needs_raise(seen: [i32; 5], got: i32, cgot: i32) -> bool {
    let [player, parent, child, _, _] = seen;
    if player < 0 || parent < 0 {
        return false;
    }
    let low = player < parent && (got == 0 || player < got);
    let lagging = child >= 0 && child < player && player > 0 && (cgot == 0 || child < cgot);
    low || lagging
}

/// Only a seated, occupied guest can be raised. Player one is a read-only reference.
pub fn pass() {
    if STATE.player_on.get() == 0 {
        return;
    }
    let first = c_api::player_one();
    if !first.is_null() {
        let parent = if c_api::swapped() != 0 {
            c_api::saved_parent()
        } else {
            holder_find::parent_of(first).unwrap_or(Address::NULL)
        };
        watch(1, first, parent, c_api::computer_of(first));
    }
    for i in 2..=PLAYER_SLOTS {
        let k = i as u32;
        let player = c_api::slot_player(k);
        if player.is_null() {
            continue;
        }
        let parent = holder_find::parent_of(player).unwrap_or(Address::NULL);
        let computer = c_api::computer_of(player);
        watch(i, player, parent, computer);
        if !c_api::slot_seated(k) || !c_api::slot_someone(k) || parent.is_null() {
            continue;
        }
        STATE.checks.fetch_add(1, Ordering::SeqCst);
        let seen = STATE.seen.at(i);
        if needs_raise(seen, STATE.got.at(i), STATE.cgot.at(i)) {
            raise(k, seen[1]);
            watch(i, c_api::slot_player(k), parent, computer);
        }
    }
}

#[cfg(test)]
/// Exercise the decision without relying on game objects.
mod tests {
    use super::{needs_raise, target};

    /// Off-tree players and computers inherit the parent level even when it is below in-room.
    #[test]
    fn inherit_when_recomputation_is_unavailable() {
        assert_eq!(target(false, 11), 11);
        assert_eq!(target(false, 10), 10);
        assert_eq!(target(true, 11), 1);
    }

    /// A continued player starts below its room. The computed level is binding until it falls.
    #[test]
    fn respects_both_previous_answers() {
        assert!(needs_raise([1, 11, 1, -1, -1], 0, 0));
        assert!(!needs_raise([10, 11, 10, -1, -1], 10, 10));
        assert!(needs_raise([5, 11, 5, -1, -1], 10, 10));
        assert!(needs_raise([11, 11, 3, -1, -1], 11, 11));
        assert!(!needs_raise([11, 11, 3, -1, -1], 11, 3));
        assert!(needs_raise([11, 11, 2, -1, -1], 11, 3));
    }

    /// The reference readings and an unreadable child never cause a pass by themselves.
    #[test]
    fn ignores_missing_levels() {
        assert!(!needs_raise([-1, 11, 1, 11, 2], 0, 0));
        assert!(!needs_raise([11, -1, 1, 11, 2], 0, 0));
        assert!(!needs_raise([11, 11, -1, 11, 2], 0, 0));
        assert!(needs_raise([1, 11, -1, 11, 2], 0, 0));
    }
}
