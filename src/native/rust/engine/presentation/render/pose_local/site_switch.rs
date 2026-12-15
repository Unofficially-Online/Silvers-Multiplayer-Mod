//! Our page (the decision's call, X4's moved instruction, the two jumps back), its unwind entry, and the switch of
//! X4's 8 bytes at JUMP_AT between X4's instruction and our jump, every other thread frozen and none inside them.
use core::sync::atomic::Ordering::{Relaxed, SeqCst};

use x4::Address;
use x4::patch::{CodePage, UnwindOp, add_unwind, freeze, write_code_checked};
use x4::thread::CONTROL;

use super::body_decide::decide;
use super::state::{PAGE_BYTES, STATE, SWITCH_ATTEMPTS, stage_set};
use super::x4_needs::{JUMP_AT, Near, RESUME, SKIP_TO, STOLEN, at, pins};

/// Bytes of X4's code the switch replaces.
const SITE_BYTES: usize = 8;
/// Our page's code before its jumps: `sub rsp,0x20; mov rcx,rsi; mov rax,imm64; call rax; add rsp,0x20;
/// test eax,eax; jnz skip` (the imm64 at 9).
const HEAD: [u8; 27] = [
    0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0xf1, 0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xd0, 0x48, 0x83,
    0xc4, 0x20, 0x85, 0xc0, 0x75, 0x16,
];
/// Where the decision's address goes in HEAD.
const IMM_AT: usize = 9;
/// The stub's allocation ends at this offset (unwind).
const ALLOC_END: u8 = 4;
/// `jmp [rip+0]; dq target`.
const JUMP_BYTES: usize = 14;
/// The stub's size: HEAD, X4's instruction, the jump back, the jump past.
const STUB_BYTES: usize = HEAD.len() + SITE_BYTES + 2 * JUMP_BYTES;

/// `jmp [rip+0]; dq target`.
fn absolute(target: usize) -> [u8; JUMP_BYTES] {
    let mut b = [0u8; JUMP_BYTES];
    b[0] = 0xff;
    b[1] = 0x25;
    b[6..].copy_from_slice(&(target as u64).to_le_bytes());
    b
}

/// The stub's bytes.
fn stub() -> [u8; STUB_BYTES] {
    let mut s = [0u8; STUB_BYTES];
    s[..HEAD.len()].copy_from_slice(&HEAD);
    let decide_at = decide as extern "C" fn(usize) -> u32 as usize as u64;
    s[IMM_AT..IMM_AT + 8].copy_from_slice(&decide_at.to_le_bytes());
    let mut o = HEAD.len();
    s[o..o + SITE_BYTES].copy_from_slice(&STOLEN);
    o += SITE_BYTES;
    s[o..o + JUMP_BYTES].copy_from_slice(&absolute(at(RESUME).value()));
    o += JUMP_BYTES;
    s[o..o + JUMP_BYTES].copy_from_slice(&absolute(at(SKIP_TO).value()));
    s
}

/// X4's 8 bytes as our jump: `jmp rel32 page; nop x3`; None when the page is out of reach.
fn ours(page: usize) -> Option<[u8; SITE_BYTES]> {
    let from = at(JUMP_AT).value() as i64 + 5;
    let d = (page as i64).wrapping_sub(from);
    if d <= i64::from(i32::MIN) || d >= i64::from(i32::MAX) {
        return None;
    }
    let mut b = [0x90u8; SITE_BYTES];
    b[0] = 0xe9;
    b[1..5].copy_from_slice(&(d as i32).to_le_bytes());
    Some(b)
}

/// The page, made once. Never install a jump without its unwind entry.
fn page() -> Option<usize> {
    let have = STATE.page.load(SeqCst);
    if have != 0 {
        return Some(have);
    }
    let code = stub();
    let page = CodePage::<PAGE_BYTES>::near(Near, |p| {
        p.address_at(0).is_some_and(|a| ours(a.value()).is_some())
            && p.write(|w| w.fill_int3(0, PAGE_BYTES as u32) && w.copy(0, &code))
    });
    let start = page.and_then(|p| p.address_at(0))?;
    let base = Address::new(x4::image::base() as usize);
    let ops = [UnwindOp::alloc(ALLOC_END, 0x20)];
    if !add_unwind(base, c"pose_local", start, STUB_BYTES as u32, JUMP_AT, &ops) {
        stage_set("unwind");
        return None;
    }
    STATE.page.store(start.value(), SeqCst);
    Some(start.value())
}

/// X4's bytes from `from` to `to`, every other thread frozen and none inside them; up to SWITCH_ATTEMPTS tries.
fn switch(from: &[u8; SITE_BYTES], to: &[u8; SITE_BYTES]) -> bool {
    let site = at(JUMP_AT);
    let lo = site.value() as u64;
    for _ in 0..SWITCH_ATTEMPTS {
        let Some(frozen) = freeze() else {
            return false;
        };
        let clear = frozen.threads().all(|(thread, _)| {
            thread.context(CONTROL).is_some_and(|c| !(c.rip() > lo && c.rip() < lo + SITE_BYTES as u64))
        });
        if !clear {
            frozen.thaw();
            x4::thread::sleep(1);
            continue;
        }
        let ok = site.load_plain::<[u8; SITE_BYTES]>() == *from && write_code_checked(site, to);
        frozen.thaw();
        return ok;
    }
    false
}

/// Our jump in X4's bytes (mode and K already set); false with the reason in the stage.
pub fn install() -> bool {
    if STATE.installed.load(SeqCst) != 0 {
        return true;
    }
    if !pins() {
        stage_set("pins");
        return false;
    }
    stage_set("page");
    let Some(jump) = page().and_then(ours) else {
        return false;
    };
    if !switch(&STOLEN, &jump) {
        stage_set("switch");
        return false;
    }
    STATE.installed.store(1, SeqCst);
    stage_set("installed");
    true
}

/// X4's bytes back while they hold our jump; idempotent, safe if never installed. The page stays (a thread may
/// still be inside it: its jumps lead back into X4).
pub fn restore() {
    STATE.mode.store(super::state::OFF, Relaxed);
    if STATE.installed.load(SeqCst) == 0 {
        return;
    }
    let Some(jump) = ours(STATE.page.load(SeqCst)) else {
        return;
    };
    if at(JUMP_AT).load_plain::<[u8; SITE_BYTES]>() != jump {
        stage_set("restore_foreign");
        return;
    }
    if switch(&jump, &STOLEN) {
        STATE.installed.store(0, SeqCst);
        stage_set("restored");
    } else {
        stage_set("stuck");
    }
}
