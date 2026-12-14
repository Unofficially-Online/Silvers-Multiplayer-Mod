//! Stage 3a. X4MP_UI_HALF=1..120 caps two fullscreen Anark updates per object. No step, Lua
//! dispatch, menu input or ordinary HUD call is dropped. The replay owns installation and restore.
mod x4_needs;

use core::sync::atomic::Ordering::{Acquire, Relaxed, Release};

use x4::data::ui::proposed::pin::IS_FULLSCREEN_MENU_DISPLAYED as MENU;
use x4::hook::Code;
use x4::patch::{self, CodePage};
use x4::{Address, AtomicU32, AtomicU64, Global, Row, gate, image, net, os, pin_ok};

use x4_needs::{BLOCK, CALL, COUNT, ENGINES, LIST, LUA, MANAGER, SCENE, SLOT};

/// The engine can repeat its layout within a millisecond. Those calls always run.
const BURST_US: u64 = 1000;
/// First sixteen objects get a clock. Further objects always run.
const SLOTS: usize = 16;
/// The scene update's original prototype.
type Scene = extern "C" fn(Address, Address, i32);
/// The scene manager's original prototype.
type Engines = extern "C" fn(Address);
/// One executable page for the scene call's leaf jump.
type Page = CodePage<4096>;
/// Allocated once, kept for subsequent sessions.
static STUB: Global<Option<Page>> = Global::new(None);
/// Installed sites, including partial installs whose rollback must be retried.
static SITES: AtomicU32 = AtomicU32::new(0);
/// Update frequency. Zero until both conditional writes succeeded.
static HZ: AtomicU32 = AtomicU32::new(0);
/// Object and last successful update end time. Only the frame thread touches this table.
static LAST: Global<[(Address, u64); SLOTS]> = Global::new([(Address::NULL, 0); SLOTS]);
/// Scene calls made and saved, engine calls made and saved, managers exempted, table full.
static COUNTS: [AtomicU64; 6] = [const { AtomicU64::new(0) }; 6];

/// The release rule with the same open upper bound, including zero and a backwards clock.
fn skip(now: u64, last: u64, interval: u64) -> bool {
    last != 0 && (BURST_US..interval).contains(&now.saturating_sub(last))
}

// Shared with the gate's test of the release rule on fixed and random timestamps.
x4::c_api_function! {
    [] x4uicap skip_due(now: u64, last: u64, interval: u64) -> i32 = i32::from(skip(now, last, interval))
}

/// Fail open for layout work if a manager cannot be positively identified as Lua-free.
fn has_lua(manager: Address) -> bool {
    let Some(list) = manager.offset(LIST).read::<Address>() else {
        return true;
    };
    let Some(count) = manager.offset(COUNT).read::<usize>() else {
        return true;
    };
    if count > 64 || (count != 0 && list.is_null()) {
        return true;
    }
    for i in 0..count {
        let Some(engine) = list.offset(i * 8).read::<Address>() else {
            return true;
        };
        let Some(table) = engine.read::<Address>() else {
            return true;
        };
        if table.is_null() || table == image::address(LUA) {
            return true;
        }
    }
    false
}

/// Dispatch one call. The time of a skip does not move its deadline.
fn update(object: Address, manager: bool, run: impl FnOnce()) {
    let hz = HZ.load(Acquire);
    if hz == 0 || !gate::on_frame_thread() || object.is_null() {
        return run();
    }
    let menu: extern "C" fn() -> u8 = MENU.as_c_fn();
    if menu() == 0 {
        return run();
    }
    if manager && has_lua(object) {
        COUNTS[4].fetch_add(1, Relaxed);
        return run();
    }
    let entries = LAST.get();
    let Some(index) = entries.iter().position(|&(key, _)| key == object || key.is_null()) else {
        COUNTS[5].fetch_add(1, Relaxed);
        return run();
    };
    let base = if manager { 2 } else { 0 };
    let last = entries[index].1;
    if skip(os::now_ns() / 1000, last, 1_000_000 / u64::from(hz)) {
        COUNTS[base + 1].fetch_add(1, Relaxed);
        return;
    }
    LAST.set_at(index, (object, last));
    run();
    LAST.set_at(index, (object, os::now_ns() / 1000));
    COUNTS[base].fetch_add(1, Relaxed);
}

/// Scene call at the dirty-bit site.
extern "C" fn scene(object: Address, root: Address, time: i32) {
    update(object, false, || SCENE.as_c_fn::<Scene>()(object, root, time));
}

/// Scene manager update through its vtable.
extern "C" fn engines(manager: Address) {
    update(manager, true, || ENGINES.as_c_fn::<Engines>()(manager));
}

/// The original call or our jump page, at the mapped call location.
fn call(target: Address) -> [u8; 5] {
    patch::call_bytes(patch::rel32(image::address(CALL), target))
}

/// The vtable entry we swap.
fn slot() -> Address {
    image::address(MANAGER).offset(SLOT)
}

/// Use the same verified image as the pin, vtable and call-site checks.
fn base() -> Address {
    Address::new(image::base() as usize)
}

/// Our scene manager target.
fn hook() -> Address {
    Code::of::<Engines>(engines).address()
}

/// The jump page must be in rel32 reach. Never rewrite a page after it has been published.
fn page() -> Option<Page> {
    if let Some(page) = STUB.get() {
        return page.holds_jump(0, Code::of::<Scene>(scene)).then_some(page);
    }
    let page = Page::near_in(base(), CALL, 0x7000_0000, |p| {
        p.address_at(0).is_some_and(|at| i32::try_from(patch::rel32(image::address(CALL), at)).is_ok())
    })?;
    if !page.write(|code| code.jump(0, Code::of::<Scene>(scene))) {
        return None;
    }
    STUB.set(Some(page));
    Some(page)
}

/// Before the first admission. Disabled by default. An explicit invalid frequency refuses the arm.
pub(super) fn install() -> bool {
    let mut value = [0; 5];
    let n = net::environment_variable(c"X4MP_UI_HALF", &mut value) as usize;
    if n == 0 || value.get(..n) == Some(b"0") {
        return SITES.load(Acquire) == 0;
    }
    let parsed = value.get(..n).and_then(|s| core::str::from_utf8(s).ok()?.parse::<u32>().ok());
    let Some(hz @ 1..=120) = parsed else {
        return false;
    };
    if SITES.load(Acquire) != 0 {
        return hz == HZ.load(Acquire) && intact();
    }
    if !gate::on_frame_thread() || !gate::active() || gate::tick() != 0 || image::base().is_null() {
        return false;
    }
    if ![&BLOCK, &SCENE, &ENGINES, &MENU].into_iter().all(pin_ok)
        || !image::bytes_are(CALL, &call(SCENE.entry()))
        || slot().read::<Address>() != Some(ENGINES.entry())
        || !slot().value().is_multiple_of(8)
        || image::address(CALL & !15).offset((CALL & 15) as usize) != image::address(CALL)
    {
        return false;
    }
    let Some(target) = page().and_then(|p| p.address_at(0)) else {
        return false;
    };
    LAST.set([(Address::NULL, 0); SLOTS]);
    for count in &COUNTS {
        count.store(0, Relaxed);
    }
    if !patch::swap_entry(slot(), ENGINES.entry(), hook()) {
        return false;
    }
    SITES.store(1, Release);
    if !patch::swap_block(base(), CALL, &call(SCENE.entry()), &call(target)) {
        restore();
        return false;
    }
    SITES.store(3, Release);
    HZ.store(hz, Release);
    true
}

/// Checked at each replay pass. A lost site ends the replay.
pub(super) fn intact() -> bool {
    match SITES.load(Acquire) {
        0 => true,
        3 => {
            slot().read::<Address>() == Some(hook())
                && STUB.get().is_some_and(|p| {
                    p.holds_jump(0, Code::of::<Scene>(scene))
                        && p.address_at(0).is_some_and(|at| image::bytes_are(CALL, &call(at)))
                })
        }
        _ => false,
    }
}

/// Put back only our own changes. Keep either failed restore visible for a retry.
pub(super) fn restore() -> bool {
    HZ.store(0, Release);
    let mut sites = SITES.load(Acquire);
    if sites & 2 != 0
        && let Some(target) = STUB.get().and_then(|p| p.address_at(0))
        && patch::swap_block(base(), CALL, &call(target), &call(SCENE.entry()))
    {
        sites &= !2;
    }
    if sites & 1 != 0 && patch::swap_entry(slot(), hook(), ENGINES.entry()) {
        sites &= !1;
    }
    SITES.store(sites, Release);
    sites == 0
}

/// Cumulative work counts. Each pair reads runs / skips.
pub(super) fn status(row: &mut Row<'_>) {
    if SITES.load(Acquire) == 0 {
        return;
    }
    row.uint("ui_half_hz", HZ.load(Relaxed));
    let count = |i: usize| COUNTS[i].load(Relaxed);
    row.key("ui_scene").append_u64(count(0)).append_text("/").append_u64(count(1));
    row.key("ui_engines").append_u64(count(2)).append_text("/").append_u64(count(3));
    row.u64("ui_lua", count(4));
    row.u64("ui_full", count(5));
}
