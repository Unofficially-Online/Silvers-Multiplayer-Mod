//! Our page (X4's head again with the prefetch in front, the jump back), its unwind entry, and the switch of X4's
//! 5 bytes at JUMP_AT between X4's instructions and our jump, every other thread frozen and none inside them. Also
//! the original-byte view of the site (overlaps / unpatch_copy) for the pins that hash BuildCache.
use core::sync::atomic::Ordering::SeqCst;

use x4::Address;
use x4::patch::{CodePage, Entry, UnwindOp, add_unwind, freeze, write_code_checked};
use x4::thread::CONTROL;

use super::state::{ISSUED, K_DEFAULT, K_MAX, PAGE_BYTES, SINCE, STATE, SWITCH_ATTEMPTS, TAIL, stage_set};
use super::x4_needs::{FLAGS_LOAD, FLAGS_OFFSET, JUMP_AT, Near, RESUME, STOLEN, at, pins};
use super::{cache_clean, cache_verify};

/// Bytes of X4's code the switch replaces.
const SITE_BYTES: usize = 5;
/// Where K's displacement (8 * K) stands in the stub.
pub const K_AT: usize = 6;
/// Includes the indirect jump and its embedded resume address.
pub const STUB_BYTES: usize = 70;
const _: () = assert!(STUB_BYTES <= PAGE_BYTES);

/// Select one counter in dead RAX. Only the path that actually executed PREFETCHT0 increments ISSUED.
/// X4's MOV and OR overwrite the scratch register and condition flags before the original branch.
pub fn stub(k: u32, resume: usize) -> [u8; STUB_BYTES] {
    let mut code = [
        0, 0, 0, // mov rsi, [rdi]
        0x48, 0x8d, 0x47, 0, // lea rax, [rdi + 8*k]
        0x4c, 0x39, 0xf8, // cmp rax, r15
        0x73, 0x16, // jae tail
        0x48, 0x8b, 0x00, // mov rax, [rax]
        0x0f, 0x18, 0x88, 0, 0, 0, 0, // prefetcht0 [rax + FLAGS_OFFSET]
        0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, // mov rax, issued
        0xeb, 0x0a, // jmp count
        0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, // tail: mov rax, tail
        0xf0, 0x48, 0xff, 0x00, // count: lock inc qword [rax]
        0, 0, // mov eax, ebx
        0, 0, 0, 0, 0, 0, // or eax, [rsi + FLAGS_OFFSET]
        0xff, 0x25, 0, 0, 0, 0, // jmp [rip]
        0, 0, 0, 0, 0, 0, 0, 0,
    ];
    code[..3].copy_from_slice(&STOLEN[..3]);
    code[K_AT] = (8 * k) as u8;
    code[18..22].copy_from_slice(&FLAGS_OFFSET.to_le_bytes());
    code[24..32].copy_from_slice(&(ISSUED.as_ptr() as usize).to_le_bytes());
    code[36..44].copy_from_slice(&(TAIL.as_ptr() as usize).to_le_bytes());
    code[48..50].copy_from_slice(&STOLEN[3..]);
    code[50..56].copy_from_slice(&FLAGS_LOAD);
    code[62..70].copy_from_slice(&resume.to_le_bytes());
    code
}

/// X4's 5 bytes as our jump `jmp rel32 page` from `site`; None when the page is out of reach.
pub fn ours_at(site: usize, page: usize) -> Option<[u8; SITE_BYTES]> {
    let d = (page as i64).wrapping_sub(site as i64 + 5);
    if d <= i64::from(i32::MIN) || d >= i64::from(i32::MAX) {
        return None;
    }
    let mut b = [0u8; SITE_BYTES];
    b[0] = 0xe9;
    b[1..5].copy_from_slice(&(d as i32).to_le_bytes());
    Some(b)
}

/// Our jump at the running image's site.
fn ours(page: usize) -> Option<[u8; SITE_BYTES]> {
    ours_at(at(JUMP_AT).value(), page)
}

/// K as asked: 0 the default, above K_MAX refused.
pub fn k_of(asked: u32) -> Option<u32> {
    match asked {
        0 => Some(K_DEFAULT),
        k if k <= K_MAX => Some(k),
        _ => None,
    }
}

/// Every other thread frozen and none with its rip in (lo, hi) (one at `lo` runs whichever bytes stand there, whole);
/// then `write`. Up to SWITCH_ATTEMPTS tries.
fn frozen_write(lo: u64, hi: u64, write: impl Fn() -> bool) -> bool {
    for _ in 0..SWITCH_ATTEMPTS {
        let Some(frozen) = freeze() else {
            return false;
        };
        let clear = frozen
            .threads()
            .all(|(thread, _)| thread.context(CONTROL).is_some_and(|c| !(c.rip() > lo && c.rip() < hi)));
        if !clear {
            frozen.thaw();
            x4::thread::sleep(1);
            continue;
        }
        let ok = write();
        frozen.thaw();
        return ok;
    }
    false
}

/// Allocate an immutable diagnostic page once. As for B01, a thread may finish the stub after restore.
fn diagnostic_page(mode: u32) -> usize {
    let verify = mode == cache_verify::VERIFY;
    if verify && !cache_verify::begin() {
        return 0;
    }
    let slot = if verify { &cache_verify::PAGE } else { &cache_clean::PAGE };
    let have = slot.load(SeqCst);
    if have != 0 {
        return have;
    }
    let counter = cache_clean::stub(at(RESUME).value());
    let saving;
    let ops = UnwindOp::saving_stub(Entry::Body);
    let (code, unwind): (&[u8], &[UnwindOp]) = if verify {
        let Some(stub) = cache_verify::stub() else { return 0 };
        saving = stub;
        (saving.bytes(), &ops)
    } else {
        (&counter, &[])
    };
    let page = CodePage::<256>::near(Near, |p| {
        p.address_at(0).is_some_and(|a| ours(a.value()).is_some())
            && p.write(|w| w.fill_int3(0, 256) && w.copy(0, code))
    });
    let Some(start) = page.and_then(|p| p.address_at(0)) else {
        return 0;
    };
    let base = Address::new(x4::image::base() as usize);
    if !add_unwind(base, c"cache_clean", start, code.len() as u32, JUMP_AT, unwind) {
        return 0;
    }
    slot.store(start.value(), SeqCst);
    start.value()
}

/// The page for lookahead `k`: made once (the stub written, its unwind entry added); while our jump is out, its K
/// byte rewritten when another K is asked (no thread inside the page's first K_AT + 1 bytes); 0 when none.
fn page(k: u32) -> usize {
    if k == cache_clean::COUNT || k == cache_verify::VERIFY {
        return diagnostic_page(k);
    }
    let have = STATE.page.load(SeqCst);
    if have != 0 {
        if STATE.k.load(SeqCst) == k {
            return have;
        }
        let byte = [(8 * k) as u8];
        let lo = have as u64;
        let ok = frozen_write(lo, lo + STUB_BYTES as u64, || {
            write_code_checked(Address::new(have).offset(K_AT), &byte)
        });
        if !ok {
            return 0;
        }
        STATE.k.store(k, SeqCst);
        return have;
    }
    let code = stub(k, at(RESUME).value());
    let page = CodePage::<PAGE_BYTES>::near(Near, |p| {
        p.address_at(0).is_some_and(|a| ours(a.value()).is_some())
            && p.write(|w| w.fill_int3(0, PAGE_BYTES as u32) && w.copy(0, &code))
    });
    let Some(start) = page.and_then(|p| p.address_at(0)) else {
        return 0;
    };
    let base = Address::new(x4::image::base() as usize);
    if !add_unwind(base, c"cache_prefetch", start, STUB_BYTES as u32, JUMP_AT, &[]) {
        stage_set("unwind");
        return 0;
    }
    STATE.k.store(k, SeqCst);
    STATE.page.store(start.value(), SeqCst);
    start.value()
}

/// The installed jump may point to the hint or to the counter. Only the hint page has a K byte.
fn selected_page() -> usize {
    match STATE.counting.load(SeqCst) {
        cache_clean::COUNT => cache_clean::PAGE.load(SeqCst),
        cache_verify::VERIFY => cache_verify::PAGE.load(SeqCst),
        _ => STATE.page.load(SeqCst),
    }
}

/// X4's 5 bytes from `from` to `to` with no thread inside them (one at the first byte runs whichever is there).
fn switch(from: &[u8; SITE_BYTES], to: &[u8; SITE_BYTES]) -> bool {
    let site = at(JUMP_AT);
    let lo = site.value() as u64;
    frozen_write(lo, lo + SITE_BYTES as u64, || {
        site.load_plain::<[u8; SITE_BYTES]>() == *from && write_code_checked(site, to)
    })
}

/// Our jump in X4's bytes with lookahead `k` (1..=K_MAX); false with the reason in the stage. A different K while
/// installed: our jump out, the page's K rewritten, our jump in again.
pub fn install(k: u32) -> bool {
    let counting = if k > K_MAX { k } else { 0 };
    if STATE.installed.load(SeqCst) != 0 {
        if STATE.counting.load(SeqCst) != counting {
            return false;
        }
        if counting != 0 || STATE.k.load(SeqCst) == k {
            return true;
        }
        restore();
        if STATE.installed.load(SeqCst) != 0 {
            return false;
        }
    }
    if !pins() {
        stage_set("pins");
        return false;
    }
    let page = page(k);
    let Some(jump) = (page != 0).then(|| ours(page)).flatten() else {
        stage_set("page");
        return false;
    };
    if counting == 0 {
        // Start a fresh window before exposing the hint page, including after a K or batch phase change.
        super::state::WINDOW.store(ISSUED.load(SeqCst), SeqCst);
        TAIL.store(0, SeqCst);
        SINCE.store(x4::gate::tick(), SeqCst);
    }
    if !switch(&STOLEN, &jump) {
        stage_set("switch");
        return false;
    }
    STATE.counting.store(counting, SeqCst);
    STATE.installed.store(1, SeqCst);
    STATE.installs.fetch_add(1, SeqCst);
    stage_set("installed");
    true
}

/// X4's bytes back while they hold our jump; idempotent, safe if never installed. The page stays (a thread may
/// still be inside it: its jump leads back into X4).
pub fn restore() {
    if STATE.installed.load(SeqCst) == 0 {
        return;
    }
    let Some(jump) = ours(selected_page()) else {
        return;
    };
    if at(JUMP_AT).load_plain::<[u8; SITE_BYTES]>() != jump {
        stage_set("restore_foreign");
        return;
    }
    if switch(&jump, &STOLEN) {
        STATE.installed.store(0, SeqCst);
        STATE.restores.fetch_add(1, SeqCst);
        stage_set("restored");
    } else {
        stage_set("stuck");
    }
}

/// [source, source + bytes) covers our jump's bytes (while installed).
pub fn overlaps(source: usize, bytes: usize) -> bool {
    if STATE.installed.load(SeqCst) == 0 || x4::image::base().is_null() || source == 0 {
        return false;
    }
    let s = at(JUMP_AT).value();
    s < source.wrapping_add(bytes) && s + SITE_BYTES > source
}

/// X4's bytes put into a copy read at `source` where it covers our jump.
pub fn unpatch_copy(source: usize, copy: &mut [u8]) {
    if !overlaps(source, copy.len()) {
        return;
    }
    unpatch_at(at(JUMP_AT).value(), source, copy);
}

/// X4's STOLEN bytes into `copy` (read at `source`) where they overlap the site at `site`.
pub fn unpatch_at(site: usize, source: usize, copy: &mut [u8]) {
    for (k, byte) in STOLEN.iter().enumerate() {
        if site + k >= source && site + k < source.wrapping_add(copy.len()) {
            copy[site + k - source] = *byte;
        }
    }
}
