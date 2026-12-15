//! Who holds the two entries, the pins (both entries' heads, the calculator loop's lock, call,
//! publication and count), and the tick check (C: scw_patch_bytes_at, scw_entry_state, scw_state,
//! scw_loop_pins, scw_steer_loop_pins, scw_pins, scw_owned,
//! scw_check).
use x4::data::spline_calculator::global::{ROUTE_QUEUE_COUNT, ROUTE_QUEUE_LOCK};
use x4::data::spline_calculator::global::{STEER_QUEUE_COUNT, STEER_QUEUE_LOCK};
use x4::data::spline_calculator::proposed::pin::RUN_HEAD;
use x4::data::spline_calculator::proposed::site::{
    PUBLISH_ROUTE_COUNT_SITE, PUBLISH_ROUTE_LOCK_SITE, PUBLISH_ROUTE_PUBLISH_SITE, PUBLISH_STEER_CALL_SITE,
    PUBLISH_STEER_COUNT_SITE, PUBLISH_STEER_LOCK_SITE, PUBLISH_STEER_PUBLISH_SITE,
};
use x4::data::spline_calculator::site::PUBLISH_ROUTE_CALL_SITE;
use x4::data::steering_flight_control_model::proposed::pin::DOCK_PATH_JOB_HEAD;
use x4::facts::Function;
use x4::image::{address, rel};
use x4::{CText, Ordering};

use super::c_api::{ENTRY_RVAS, STUBS};
use super::page_write::{entry_distance, page_ok, page_reaches};
use super::state::STATE;
use super::types::{CALL_OPCODE, ENTRY_BYTES, INT3, JUMP_OPCODE, ORIGINAL};

/// `lea rcx, [rip+d32]`'s first bytes (the loop's lock).
const LEA_RCX: [u8; 3] = [0x48, 0x8d, 0x0d];
/// `xchg [rbx+0xa8], eax`: the route published.
const XCHG_ROUTE: [u8; 6] = [0x87, 0x83, 0xa8, 0x00, 0x00, 0x00];
/// `xchg [rbx+0x58], eax`: the steering job published.
const XCHG_STEER: [u8; 3] = [0x87, 0x43, 0x58];
/// `sub qword [rip+d32], imm8`'s first bytes (the count's decrement).
const SUB_QWORD: [u8; 3] = [0x48, 0x83, 0x2d];
/// The lea's bytes; its displacement after the first three.
const LEA_BYTES: usize = 7;
/// A call's bytes; its displacement after the opcode.
const CALL_BYTES: usize = 5;
/// The decrement's bytes: displacement after the first three, the immediate last.
const SUB_BYTES: usize = 8;
/// The decrement's immediate: one job.
const SUB_ONE: u8 = 1;

/// The bytes entry `i` holds while ours: jmp rel32 to its stub, two int3 (C's scw_patch_bytes_at).
pub fn patch_bytes(i: usize) -> [u8; ENTRY_BYTES] {
    let rel = entry_distance(i, STATE.page.get().offset(STUBS[i] as usize)) as i32;
    let d = rel.to_le_bytes();
    [JUMP_OPCODE, d[0], d[1], d[2], d[3], INT3, INT3]
}

/// Entry `i`: 0 X4's bytes, 1 ours, -1 anything else (C's scw_entry_state; plain reads of X4's code).
pub fn entry_state(i: usize) -> i32 {
    let now = address(ENTRY_RVAS[i]).load_plain::<[u8; ENTRY_BYTES]>();
    if now == ORIGINAL {
        return 0;
    }
    let page = STATE.page.get();
    if !page.is_null() && page_reaches(page) && now == patch_bytes(i) {
        return 1;
    }
    -1
}

/// Both entries: 0 both X4's, 1 both ours, -1 anything else (one of each too) (C's scw_state).
pub fn entries_state() -> i32 {
    let (a, b) = (entry_state(0), entry_state(1));
    if a == b { a } else { -1 }
}

/// The 9.00 RVA a rel32 `d` reaches from `end` (C's X4REL).
fn reached(end: u32, d: [u8; 4]) -> u32 {
    rel(end, i32::from_le_bytes(d))
}

/// The displacement in `bytes` at `at`.
fn disp(bytes: &[u8], at: usize) -> [u8; 4] {
    [bytes[at], bytes[at + 1], bytes[at + 2], bytes[at + 3]]
}

/// The loop's part for one queue: the lock it takes (`lock_site`), its call of the entry (`call_site`), the
/// publication (`publish`), only then the count's decrement (`count_site`); guarded reads, all four first.
struct LoopPart {
    /// `lea rcx, [lock]`.
    lock_site: u32,
    /// `call entry`.
    call_site: u32,
    /// The xchg that publishes.
    publish_site: u32,
    /// `sub qword [count], 1`.
    count_site: u32,
    /// The lock's RVA.
    lock: u32,
    /// The entry's RVA.
    entry: u32,
    /// The count's RVA.
    count: u32,
}

/// The loop part holds X4's bytes and reaches its lock, entry and count.
fn loop_part_ok<const XCHG: usize>(part: &LoopPart, xchg: [u8; XCHG]) -> bool {
    let a = address(part.lock_site).read::<[u8; LEA_BYTES]>();
    let b = a.and_then(|_| address(part.call_site).read::<[u8; CALL_BYTES]>());
    let c = b.and_then(|_| address(part.publish_site).read::<[u8; XCHG]>());
    let e = c.and_then(|_| address(part.count_site).read::<[u8; SUB_BYTES]>());
    let (Some(a), Some(b), Some(c), Some(e)) = (a, b, c, e) else {
        return false;
    };
    a[..3] == LEA_RCX
        && reached(part.lock_site + LEA_BYTES as u32, disp(&a, 3)) == part.lock
        && b[0] == CALL_OPCODE
        && reached(part.call_site + CALL_BYTES as u32, disp(&b, 1)) == part.entry
        && c == xchg
        && e[..3] == SUB_QWORD
        && e[7] == SUB_ONE
        && reached(part.count_site + SUB_BYTES as u32, disp(&e, 3)) == part.count
}

/// The calculator loop's route part (C's scw_loop_pins).
pub fn route_loop_ok() -> bool {
    let part = LoopPart {
        lock_site: PUBLISH_ROUTE_LOCK_SITE.rva,
        call_site: PUBLISH_ROUTE_CALL_SITE.rva,
        publish_site: PUBLISH_ROUTE_PUBLISH_SITE.rva,
        count_site: PUBLISH_ROUTE_COUNT_SITE.rva,
        lock: ROUTE_QUEUE_LOCK.rva,
        entry: ENTRY_RVAS[0],
        count: ROUTE_QUEUE_COUNT.rva,
    };
    loop_part_ok(&part, XCHG_ROUTE)
}

/// The calculator loop's steering part (C's scw_steer_loop_pins).
pub fn steer_loop_ok() -> bool {
    let part = LoopPart {
        lock_site: PUBLISH_STEER_LOCK_SITE.rva,
        call_site: PUBLISH_STEER_CALL_SITE.rva,
        publish_site: PUBLISH_STEER_PUBLISH_SITE.rva,
        count_site: PUBLISH_STEER_COUNT_SITE.rva,
        lock: STEER_QUEUE_LOCK.rva,
        entry: ENTRY_RVAS[1],
        count: STEER_QUEUE_COUNT.rva,
    };
    loop_part_ok(&part, XCHG_STEER)
}

/// One entry's head pin read into the state's copy and hashed, starting with X4's seven bytes.
fn head_ok(pin: &'static Function) -> bool {
    STATE.pin_body.with_mut(|body| {
        address(pin.rva).read_into(body)
            && x4::mem::hash_ok(body, pin.sha())
            && body[..ENTRY_BYTES] == ORIGINAL
    })
}

/// Both entries' functions and both loop parts are X4's own (C's scw_pins).
pub fn pins_ok() -> bool {
    if !head_ok(&RUN_HEAD) || !route_loop_ok() {
        return false;
    }
    head_ok(&DOCK_PATH_JOB_HEAD) && steer_loop_ok()
}

/// An installed phase owns both entry jumps and the complete trampoline page.
pub fn owned() -> bool {
    !STATE.installed.is_set() || (entries_state() == 1 && page_ok())
}

/// Every gate tick: the rows flushed; false (stop) when a failure was counted or a site or the page changed (C's
/// scw_check).
pub fn check() -> bool {
    if STATE.watch.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    if !owned() {
        STATE.watch.stage.set(CText::of(c"site_changed"));
        STATE.watch.failures.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    true
}
