//! Learn a recipe only from the observed results of a full Windows unwind in the guarded scope.
use core::sync::atomic::{AtomicI32, AtomicI64, Ordering};

use crate::guard::{FrameWalk, Scope};
use crate::thunk::registration::Function;
use crate::{Address, Register};

use super::directory;
use super::runtime::{
    Entry, Recipe, Runtime, increment, x4uw_unwind_fast_frame_register, x4uw_unwind_fast_index,
    x4uw_unwind_fast_slot,
};

/// The slots of unwind_fast_reg, in the order in which the C cache stores them.
pub(super) const REGISTERS: [Register; 8] = [
    Register::Rbx,
    Register::Rbp,
    Register::Rsi,
    Register::Rdi,
    Register::R12,
    Register::R13,
    Register::R14,
    Register::R15,
];

/// KNONVOLATILE_CONTEXT_POINTERS, including the preceding sixteen floating register pointers.
#[derive(Default)]
#[repr(C)]
pub(super) struct Sources {
    floating: [u64; 16],
    integer: [u64; 16],
}

/// Before and after one RtlVirtualUnwind call, with the code's permanent registration if it has one.
pub(super) struct Observed<'a> {
    pub rip: u64,
    pub sp: u64,
    pub before: [u64; 8],
    pub after: &'a FrameWalk,
    pub sources: &'a Sources,
    pub base: u64,
    pub function: *mut Function,
    pub entry: *mut Entry,
    pub high: u64,
    pub epoch: i32,
}

impl Observed<'_> {
    /// A stub must stay on one page. Otherwise the bytes must belong to the active image or this module.
    fn permanent(&self, state: &Runtime) -> bool {
        if state.own_state.load(Ordering::Relaxed) == 0 {
            directory::prepare_own(state);
        }
        if !self.entry.is_null() {
            return (self.rip & 0xfff) <= 4096 - 32;
        }
        let end = self.rip.wrapping_sub(self.base).wrapping_add(32);
        // SAFETY: only read the permanent base and span after the corresponding cache is ready.
        unsafe {
            if state.image_state.load(Ordering::Acquire) == 1 && self.base == state.image_base.read() {
                return end <= state.image_span.read();
            }
            state.own_state.load(Ordering::Acquire) == 1
                && self.base == state.own_base.read()
                && end <= state.own_span.read()
        }
    }

    /// If a frame register participates, the distance to the original Rsp must fit the signed guard.
    fn guard(&self) -> Option<(u8, i32)> {
        // SAFETY: this is the function record just used by the guarded Windows walk.
        let reg = unsafe { x4uw_unwind_fast_frame_register(self.base, self.function) };
        if reg < 0 || reg == i32::from(Register::Rsp.number()) {
            return None;
        }
        if reg == 0 {
            return Some((0xff, 0));
        }
        let i = usize::try_from(x4uw_unwind_fast_index(reg as u32)).ok()?;
        let delta = self.before[i].wrapping_sub(self.sp) as i64;
        Some((i as u8, i32::try_from(delta).ok()?))
    }

    /// Keep only restorations from known stack words. A changed register without a source refuses the frame.
    fn restored(&self, scope: &Scope, recipe: &mut Recipe) -> Option<()> {
        for (reg, &at) in self.sources.integer.iter().enumerate() {
            let index = usize::try_from(x4uw_unwind_fast_index(reg as u32)).ok();
            if at == 0 {
                if let Some(i) = index
                    && self.after.register(REGISTERS[i]) != self.before[i]
                {
                    return None;
                }
                continue;
            }
            let i = index?;
            if at < self.sp || at.wrapping_add(8) > self.high {
                return None;
            }
            let offset = i32::try_from(at - self.sp).ok()?;
            if scope.read::<u64>(Address::new(at as usize)) != self.after.register(REGISTERS[i]) {
                return None;
            }
            recipe.mask |= 1 << i;
            recipe.offsets[i] = offset;
        }
        Some(())
    }

    /// The return word and every reported source must reproduce the Windows result before reading code.
    fn recipe(&self, scope: &Scope) -> Option<Recipe> {
        let (guard, guard_delta) = self.guard()?;
        let next = self.after.rsp();
        if next < self.sp.wrapping_add(8) {
            return None;
        }
        let delta = i32::try_from(next.wrapping_sub(self.sp)).ok()?;
        if next > self.high
            || scope.read::<u64>(Address::new(next.wrapping_sub(8) as usize)) != self.after.rip()
        {
            return None;
        }
        let mut recipe = Recipe {
            epoch: self.epoch,
            rip: self.rip,
            delta,
            guard_delta,
            guard,
            entry: self.entry,
            ..Recipe::default()
        };
        self.restored(scope, &mut recipe)?;
        scope.copy(&mut recipe.code, Address::new(self.rip as usize));
        Some(recipe)
    }

    /// A failed check, a full probe chain or a competing writer leaves the cache unchanged.
    pub(super) fn learn(&self, state: &Runtime, scope: &Scope) {
        if self.permanent(state)
            && let Some(recipe) = self.recipe(scope)
            && let Some(slot) = candidate(&recipe)
            && publish(slot, &recipe)
        {
            increment(state.learned);
        }
    }
}

/// Skip odd slots. A matching live code sequence already learned at another frame distance wins.
fn candidate(recipe: &Recipe) -> Option<*mut Recipe> {
    for probe in 0..4 {
        let slot = x4uw_unwind_fast_slot(recipe.rip, probe);
        // SAFETY: the engine returns one permanent slot per probe. Take snapshots, never borrow the slot.
        unsafe {
            let seq = AtomicI32::from_ptr(&raw mut (*slot).seq);
            if seq.load(Ordering::Acquire) & 1 != 0 {
                continue;
            }
            let rip = (&raw const (*slot).rip).read_volatile();
            if rip == recipe.rip {
                if (&raw const (*slot).epoch).read_volatile() == recipe.epoch
                    && (&raw const (*slot).code).read_volatile() == recipe.code
                {
                    return None;
                }
                return Some(slot);
            }
            if rip == 0 || (&raw const (*slot).epoch).read_volatile() != recipe.epoch {
                return Some(slot);
            }
        }
    }
    None
}

/// Claim the exact sequence, clear Rip, fill the recipe and publish Rip just before the next even sequence.
fn publish(slot: *mut Recipe, recipe: &Recipe) -> bool {
    // SAFETY: the sequence word is interlocked. Only the successful claimant writes the record's fields.
    unsafe {
        let seq = AtomicI32::from_ptr(&raw mut (*slot).seq);
        let s = seq.load(Ordering::Relaxed);
        if s & 1 != 0
            || seq.compare_exchange(s, s.wrapping_add(1), Ordering::SeqCst, Ordering::SeqCst).is_err()
        {
            return false;
        }
        (&raw mut (*slot).rip).write_volatile(0);
        (*slot).epoch = recipe.epoch;
        (*slot).delta = recipe.delta;
        (*slot).guard_delta = recipe.guard_delta;
        (*slot).offsets = recipe.offsets;
        (*slot).mask = recipe.mask;
        (*slot).guard = recipe.guard;
        (*slot).entry = recipe.entry;
        AtomicI64::from_ptr(&raw mut (*slot).memo).store(0, Ordering::Relaxed);
        (*slot).code = recipe.code;
        (&raw mut (*slot).rip).write_volatile(recipe.rip);
        seq.swap(s.wrapping_add(2), Ordering::SeqCst);
    }
    true
}
