//! The entry transition shared by installation, rollback and restoration.
use x4::{CText, patch, thread};

use super::c_api as c;
use super::types::{HOOKS, PATCH};
use super::x4_needs::entry;

/// Whether the transition expects the game's original entry or our jump.
pub enum Direction {
    /// Replace the verified original prefix with the wrapper jump.
    Install,
    /// Restore the original bytes only while the entry still belongs to this hook.
    Restore,
}

/// A thread at the entry can take either version. Only the interior of the full prefix is busy.
fn clear(index: usize) -> bool {
    let start = entry(index).value() as u64;
    let end = start.wrapping_add(c::prefix_len(index) as u64);
    let mut i = 0;
    while i < c::frozen_count() {
        let Some(context) = c::frozen_thread(i).and_then(|handle| handle.context(thread::CONTROL)) else {
            return false;
        };
        if context.rip() > start && context.rip() < end {
            return false;
        }
        i += 1;
    }
    true
}

/// Compare and replace exactly five bytes while the gate holds the other threads.
pub fn switch(index: usize, direction: Direction) -> bool {
    for _ in 0..200 {
        if c::freeze() == 0 {
            return false;
        }
        if !clear(index) {
            c::thaw();
            c::busy.set(c::busy.get().wrapping_add(1));
            thread::sleep(1);
            continue;
        }
        let site = entry(index);
        let before = &c::prefix(index)[..PATCH];
        let after = c::patch_bytes(index);
        let (from, to) = match direction {
            Direction::Install => (before, after.as_slice()),
            Direction::Restore => (after.as_slice(), before),
        };
        let ok = c::matches(site, from) && patch::write_code_checked(site, to);
        c::thaw();
        return ok;
    }
    false
}

/// Only the first five bytes can change, even for longer original instructions.
fn original(index: usize) -> bool {
    c::matches(entry(index), &c::prefix(index)[..PATCH])
}

/// A site is ours only if the entire jump still agrees.
fn ours(index: usize) -> bool {
    c::matches(entry(index), &c::patch_bytes(index))
}

/// Undo earlier changes in reverse, then inspect every site before disabling the pin view.
pub fn rollback(failed: usize) {
    for i in (0..failed).rev() {
        switch(i, Direction::Restore);
    }
    let mut clean = true;
    for i in 0..HOOKS {
        clean &= original(i);
    }
    if clean {
        c::publish(0);
    }
}

/// No ownership check is required before installation.
pub fn owned() -> bool {
    c::installed.get() == 0 || (0..HOOKS).all(ours)
}

/// Report lost ownership once on the frame thread.
pub fn check() {
    if c::installed.get() != 0 && c::intact.get() != 0 && !owned() {
        c::intact.set(0);
        c::stage(CText::of(c"site_changed"));
        c::fail();
    }
}

/// Leave foreign bytes alone, still restoring every entry we own.
pub fn restore() {
    if c::installed.get() == 0 {
        return;
    }
    let mut clean = true;
    for i in (0..HOOKS).rev() {
        if !original(i) && (!ours(i) || !switch(i, Direction::Restore)) {
            clean = false;
        }
    }
    c::ready.set(0);
    if !clean {
        c::stage(CText::of(c"restore_foreign"));
        c::intact.set(0);
        return;
    }
    c::publish(0);
    c::installed.set(0);
    c::restored.set(1);
    c::stage(CText::of(c"restored"));
}
