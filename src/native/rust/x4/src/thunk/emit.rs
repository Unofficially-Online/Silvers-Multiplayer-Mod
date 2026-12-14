//! Fill an unpublished page or a private comparison buffer. The selected C table owns the targets.
use crate::data::npc_speech::proposed::site;
use crate::{Ptr, image, patch};

use super::PAGE_SIZE;
use super::types::*;

/// The C unit selects the validator, unwind lookup and both NPC writers independently.
#[repr(C)]
struct Callbacks {
    valid: extern "C" fn(*const Recipe) -> i32,
    unwind: extern "C" fn(u32) -> *const UnwindRecipe,
    deadline: extern "C" fn(*mut u8, usize, Ptr, Ptr, Ptr, Ptr) -> usize,
    ready: extern "C" fn(*mut u8, usize, Ptr, Ptr) -> usize,
}

/// A copied frame uses the register jump so the unwinder does not mistake it for a tail epilogue.
fn r11_jump(target: usize) -> [u8; 13] {
    let mut code = [0; 13];
    code[..2].copy_from_slice(&[0x49, 0xbb]);
    code[2..10].copy_from_slice(&target.to_le_bytes());
    code[10..].copy_from_slice(&[0x41, 0xff, 0xe3]);
    code
}

/// The absolute jump used by the C installers and tests on their own writable pages.
#[unsafe(no_mangle)]
extern "C" fn thunk_absolute_jump(out: *mut u8, target: Ptr) {
    // SAFETY: the C builder reserves exactly one complete absolute jump at out.
    unsafe { out.cast::<[u8; 14]>().write(patch::absolute_jump(target as usize)) };
}

/// The corresponding register jump for a copied frame.
#[unsafe(no_mangle)]
extern "C" fn thunk_r11_jump(out: *mut u8, target: Ptr) {
    // SAFETY: the C builder reserves the 13-byte register jump at out.
    unsafe { out.cast::<[u8; 13]>().write(r11_jump(target as usize)) };
}

/// Copy the prologue and return to its end, placing any frame metadata before the dispatch jump.
fn trampoline(out: &mut [u8], r: &Recipe, entry: usize, unwind: Option<&UnwindRecipe>) {
    let n = r.prefix_size as usize;
    let resume = entry.wrapping_add(n);
    out[..n].copy_from_slice(&r.prefix[..n]);
    if let Some(u) = unwind {
        out[n..n + 13].copy_from_slice(&r11_jump(resume));
        let start = u.info_offset as usize;
        let len = u.info_size as usize;
        out[start..start + len].copy_from_slice(&u.info[..len]);
    } else {
        out[n..n + 14].copy_from_slice(&patch::absolute_jump(resume));
    }
    if matches!(r.kind, PAIR | UNWIND_PAIR) {
        let at = r.dispatch as usize;
        out[at..at + 14].copy_from_slice(&patch::absolute_jump(r.target.value()));
    }
}

/// Forward the two NPC recipes to their own writers with the mapped continuation addresses in order.
fn npc(out: &mut [u8], r: &Recipe, callbacks: &Callbacks) -> bool {
    let target = r.target.as_c().cast();
    if r.kind == DEADLINE {
        (callbacks.deadline)(
            out.as_mut_ptr(),
            out.len(),
            target,
            image::p(site::DEADLINE_RESUME.rva).cast(),
            image::p(site::DEADLINE_FINISHED.rva).cast(),
            image::p(site::DEADLINE_PENDING.rva).cast(),
        ) == 247
    } else {
        (callbacks.ready)(out.as_mut_ptr(), out.len(), target, image::p(site::READY_RESUME.rva).cast()) == 144
    }
}

/// A validated slot is zeroed in full, including unused bytes after a short instruction sequence.
fn write_slot(out: &mut [u8], r: &Recipe, entry: usize, callbacks: &Callbacks) -> bool {
    out.fill(0);
    let target = r.target.value();
    match r.kind {
        JUMP => out[..14].copy_from_slice(&patch::absolute_jump(target)),
        POINTER => out[..8].copy_from_slice(&target.to_le_bytes()),
        TRAMPOLINE | PAIR => trampoline(out, r, entry, None),
        UNWIND_TRAMPOLINE | UNWIND_PAIR => {
            // SAFETY: the validator found this immutable record in the permanent table for this offset.
            let u = unsafe { &*(callbacks.unwind)(r.offset) };
            trampoline(out, r, entry, Some(u));
        }
        NESTED => {
            out[..3].copy_from_slice(&[0x48, 0x8b, 0xcf]); // rcx = rdi
            out[3..17].copy_from_slice(&patch::absolute_jump(target));
        }
        ROTATION_FORWARD => {
            out[..6].copy_from_slice(&[0x4c, 0x8b, 0xc7, 0x4d, 0x8b, 0xcd]); // r8 = rdi, r9 = r13
            out[6..20].copy_from_slice(&patch::absolute_jump(target));
        }
        DEADLINE | READY => return npc(out, r, callbacks),
        _ => return false,
    }
    true
}

/// A refused recipe leaves the output untouched, including when the caller supplied no output.
#[unsafe(no_mangle)]
extern "C" fn x4b5_emit_slot_at(
    out: *mut u8,
    r: *const Recipe,
    entry: *mut u8,
    callbacks: &Callbacks,
) -> i32 {
    if out.is_null() || (callbacks.valid)(r) == 0 {
        return 0;
    }
    // SAFETY: the validator checked r and all occupied ranges. The caller owns the writable slot.
    let r = unsafe { &*r };
    // SAFETY: C supplies a slot or a comparison buffer of at least the validated size.
    let bytes = unsafe { core::slice::from_raw_parts_mut(out, r.size as usize) };
    i32::from(write_slot(bytes, r, entry as usize, callbacks))
}

/// A normal table entry is mapped before the inner output and recipe checks.
#[unsafe(no_mangle)]
extern "C" fn x4b5_emit_slot(out: *mut u8, r: *const Recipe, callbacks: &Callbacks) -> i32 {
    // SAFETY: this entry takes a row from the permanent table, as distinct from emit_slot_at's test input.
    let entry = image::p(unsafe { (*r).entry });
    x4b5_emit_slot_at(out, r, entry, callbacks)
}

/// Clear the page before the engine checks even its first slot.
#[unsafe(no_mangle)]
extern "C" fn thunk_clear_page(page: *mut u8) {
    // SAFETY: the caller has a private writable page of PAGE_SIZE bytes.
    unsafe { page.write_bytes(0, PAGE_SIZE as usize) };
}

/// The optional world wait entry is last and belongs to its own writer.
#[unsafe(no_mangle)]
extern "C" fn x4b5_finish_page(page: *mut u8, finish: Option<extern "C" fn(*mut u8)>) {
    if let Some(finish) = finish {
        finish(page);
    }
}
