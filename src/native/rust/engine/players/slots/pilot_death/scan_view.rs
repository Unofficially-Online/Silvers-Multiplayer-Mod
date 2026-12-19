//! A player 2..N's signal leak scan judged in that player's own view (native_gate_pilot_scan_own_view, default on).
//! X4's scan routine (run for every player, scan.rs) ends a leak's checks with the leak's place on the screen: its
//! projection through this PC's camera, which during the simulation is player 1's view on every PC, so a leak
//! centred on player 2's screen failed on both clients and its scan never started. The routine's call of the
//! projection goes to `project` through a stub on the slots' near page: inside a slot k's scope (2..N) the answer
//! comes from the leak's position in that player's own view frame, which the routine computed just before (its
//! frame slot, `FRAME_FROM_OUT` past the out pair it passes), with fixed optics (equal on every PC); player 1 and
//! every run outside a slot's scope keep X4's call. The call's five bytes cross a 16-byte block (one
//! compare-and-swap cannot hold them): switched in one thread freeze, none of the frozen threads inside them (as
//! head_own's teleport_view). Status: scanview=installed/by slot/by pc why=..
use core::ffi::c_int;
use core::sync::atomic::{AtomicBool, AtomicU32, AtomicU64, Ordering};

use x4::hook::Code;
use x4::patch::{self, CodePage};
use x4::thread::{CONTROL, sleep};
use x4::{Address, Row, image};

use super::c_api;
use super::entry_sites::PAGE_BYTES;
use super::numbers::{PVEHK_SCAN_VIEW_PROJECT, PVEHK_SCAN_VIEW_SITE, PVEHK_SCAN_VIEW_STUB};
use super::types::{PLAYER_SLOTS, SCAN_POSTS};

/// The bytes of the re-pointed `call rel32` (x86).
const CALL_BYTES: usize = 5;
/// The stub's room on the page: `int3` over it before the jump.
const STUB_ROOM: u32 = 0x20;
/// The leak's position in the scanning player's view frame (x, y, z; z the depth ahead) in the routine's own frame:
/// this many bytes past the out pair it passes to the projection (both slots pinned with the routine's body).
const FRAME_FROM_OUT: usize = 0xb0;
/// The fixed optics' vertical half-angle tangent: tan(35 degrees), a 70-degree vertical field of view.
const TAN_Y: f32 = 0.700_207_5;
/// The fixed optics' horizontal half-angle tangent: TAN_Y at 16:9.
const TAN_X: f32 = TAN_Y * 16.0 / 9.0;
/// The answer for a point not ahead: far off the screen.
const AWAY: f32 = 1.0e6;
/// Tries of a switch while a frozen thread stands inside the site.
const SWITCH_TRIES: usize = 8;
/// The thousandths the rows show a screen position in.
const MILLI: f64 = 1000.0;

/// Who answered the last projection: none yet.
const BY_NONE: u32 = 0;
/// ...the scanning slot's own view.
const BY_SLOT: u32 = 1;
/// ...X4's call (this PC's camera).
const BY_PC: u32 = 2;

/// The setting (gate.pilot_death's third argument).
static ON: AtomicBool = AtomicBool::new(false);
/// The site re-pointed to the stub.
static INSTALLED: AtomicBool = AtomicBool::new(false);
/// Why the last install or restore ended as it did: an index of WHYS.
static WHY: AtomicU32 = AtomicU32::new(0);
/// The reasons the status row shows (WHY's values).
const WHYS: [&str; 13] = [
    "none", "ok", "off", "no_scan", "pin", "bytes", "no_page", "reach", "stub", "freeze", "held", "write",
    "busy",
];
/// The last reason, restored.
const RESTORED: &str = "restored";
/// X4's five bytes at the site (in the low bytes).
static SAVED: AtomicU64 = AtomicU64::new(0);
/// The five bytes written there.
static PATCHED: AtomicU64 = AtomicU64::new(0);
/// Projections answered from a slot's own view.
static ANSWERS_SLOT: AtomicU64 = AtomicU64::new(0);
/// Projections X4's call answered.
static ANSWERS_PC: AtomicU64 = AtomicU64::new(0);
/// The last answer's x and y (f32 bits) and who gave it.
static LAST_X: AtomicU32 = AtomicU32::new(0);
/// See LAST_X.
static LAST_Y: AtomicU32 = AtomicU32::new(0);
/// See LAST_X: BY_NONE, BY_SLOT or BY_PC.
static LAST_BY: AtomicU32 = AtomicU32::new(BY_NONE);

/// X4's projection as the routine calls it: (camera, out pair, point) -> the out pair.
type Project = extern "C" fn(Address, Address, Address) -> Address;

/// The setting, before the module's first pass installs its sites.
pub fn set_on(on: bool) {
    ON.store(on, Ordering::Relaxed);
}

/// A projection inside the scope of slot `k` is answered from that slot's own view (2..N); else by X4's call.
pub fn by_slot(k: u32) -> bool {
    (2..=PLAYER_SLOTS).contains(&k)
}

/// The magnitude of `v` (the tests' screen edge).
#[cfg(test)]
fn magnitude(v: f32) -> f32 {
    if v < 0.0 { -v } else { v }
}

/// The position on the screen (x, y from the centre, 1 at an edge) of a point at `x, y, z` of a view's frame (z the
/// depth ahead), through the fixed optics; a point not ahead is far off.
pub fn screen(x: f32, y: f32, z: f32) -> [f32; 2] {
    if z.is_nan() || z <= 0.0 {
        return [AWAY, AWAY];
    }
    [x / (z * TAN_X), y / (z * TAN_Y)]
}

/// Inside the screen's edges (the routine's own thresholds then narrow it; the tests' measure).
#[cfg(test)]
fn on_screen(p: [f32; 2]) -> bool {
    magnitude(p[0]) < 1.0 && magnitude(p[1]) < 1.0
}

/// The routine's call of the projection, re-pointed here through the stub.
pub extern "C" fn project(camera: Address, out: Address, point: Address) -> Address {
    if by_slot(c_api::scope_slot()) && !out.is_null() {
        let [x, y, z, _] = out.offset(FRAME_FROM_OUT).load_plain::<[f32; 4]>();
        let p = screen(x, y, z);
        out.store_plain([p[0], p[1], 0.0f32, 0.0f32]);
        ANSWERS_SLOT.fetch_add(1, Ordering::Relaxed);
        note(p, BY_SLOT);
        return out;
    }
    let entry = image::address_in(c_api::native_base(), PVEHK_SCAN_VIEW_PROJECT);
    let native: Project = entry.as_c_fn().expect("scan view projection");
    let answer = native(camera, out, point);
    ANSWERS_PC.fetch_add(1, Ordering::Relaxed);
    if !answer.is_null() {
        note(answer.load_plain::<[f32; 2]>(), BY_PC);
    }
    answer
}

/// Keep the last answer for the rows.
fn note(p: [f32; 2], by: u32) {
    LAST_X.store(p[0].to_bits(), Ordering::Relaxed);
    LAST_Y.store(p[1].to_bits(), Ordering::Relaxed);
    LAST_BY.store(by, Ordering::Relaxed);
}

/// Every answer so far (a run's rows compare it before and after).
pub fn answers() -> u64 {
    ANSWERS_SLOT.load(Ordering::Relaxed) + ANSWERS_PC.load(Ordering::Relaxed)
}

/// The rows' part for a run: ' screen=<x>,<y> by=slot|pc' (thousandths, 1000 at an edge) when the run reached the
/// projection (`answered`), ' screen=none' when it did not.
pub fn row_part(row: &mut Row<'_>, answered: bool) {
    let by = LAST_BY.load(Ordering::Relaxed);
    if !answered || by == BY_NONE {
        row.append_text(" screen=none");
        return;
    }
    let x = f64::from(f32::from_bits(LAST_X.load(Ordering::Relaxed))) * MILLI;
    let y = f64::from(f32::from_bits(LAST_Y.load(Ordering::Relaxed))) * MILLI;
    row.append_text(" screen=").append_i64(x4::float::to_i64_c(x));
    row.append_text(",").append_i64(x4::float::to_i64_c(y));
    row.append_text(if by == BY_SLOT { " by=slot" } else { " by=pc" });
}

/// The status row's part: ' scanview=<installed>/<by slot>/<by pc> scanview_why=<why>'.
pub fn status(row: &mut Row<'_>) {
    row.append_text(" scanview=").append_int(c_int::from(INSTALLED.load(Ordering::Relaxed)));
    row.append_text("/").append_u64(ANSWERS_SLOT.load(Ordering::Relaxed));
    row.append_text("/").append_u64(ANSWERS_PC.load(Ordering::Relaxed));
    row.append_text(" scanview_why=").append_text(why());
}

/// Why the last install or restore ended as it did.
fn why() -> &'static str {
    let i = WHY.load(Ordering::Relaxed) as usize;
    if i == WHYS.len() { RESTORED } else { WHYS.get(i).copied().unwrap_or("?") }
}

/// Keep `why` (one of WHYS, or RESTORED) for the status row.
fn set_why(why: &'static str) {
    let i = WHYS.iter().position(|&w| w == why).unwrap_or(WHYS.len());
    WHY.store(u32::try_from(i).unwrap_or(0), Ordering::Relaxed);
}

/// Five bytes in the low bytes of a u64.
fn pack(bytes: [u8; CALL_BYTES]) -> u64 {
    let mut word = [0u8; 8];
    word[..CALL_BYTES].copy_from_slice(&bytes);
    u64::from_le_bytes(word)
}

/// The low five bytes of a u64.
fn unpack(word: u64) -> [u8; CALL_BYTES] {
    let bytes = word.to_le_bytes();
    [bytes[0], bytes[1], bytes[2], bytes[3], bytes[4]]
}

/// After the scan's entry and its posts (the body's pin is checked before the posts change it).
pub fn install() {
    if INSTALLED.load(Ordering::Relaxed) {
        return;
    }
    match try_install() {
        Ok(()) => {
            INSTALLED.store(true, Ordering::Relaxed);
            set_why("ok");
        }
        Err(why) => set_why(why),
    }
}

/// The checks, the stub, then the site in one freeze.
fn try_install() -> Result<(), &'static str> {
    if !ON.load(Ordering::Relaxed) {
        return Err("off");
    }
    if c_api::scan_installed() == 0 {
        return Err("no_scan");
    }
    let posts = c_int::try_from(SCAN_POSTS).unwrap_or(c_int::MAX);
    if c_api::scan_body_pinned() == 0 && c_api::scan_posts_installed() != posts {
        return Err("pin");
    }
    let base = c_api::native_base();
    let site = image::address_in(base, PVEHK_SCAN_VIEW_SITE);
    let to_x4 = patch::rel32(site, image::address_in(base, PVEHK_SCAN_VIEW_PROJECT));
    let original = patch::call_bytes(to_x4);
    if i32::try_from(to_x4).is_err() || site.load_plain::<[u8; CALL_BYTES]>() != original {
        return Err("bytes");
    }
    let Some(page) = CodePage::<PAGE_BYTES>::from_c(c_api::page().as_c()) else {
        return Err("no_page");
    };
    let to_stub = patch::rel32(site, c_api::page().offset(PVEHK_SCAN_VIEW_STUB as usize));
    if i32::try_from(to_stub).is_err() {
        return Err("reach");
    }
    let hook = Code::of::<Project>(project);
    if !page.write_executable(|out| {
        out.fill_int3(PVEHK_SCAN_VIEW_STUB, STUB_ROOM) && out.jump(PVEHK_SCAN_VIEW_STUB, hook)
    }) {
        return Err("stub");
    }
    let patched = patch::call_bytes(to_stub);
    switch(site, original, patched)?;
    SAVED.store(pack(original), Ordering::Relaxed);
    PATCHED.store(pack(patched), Ordering::Relaxed);
    Ok(())
}

/// The site from `from` to `to`, every other thread frozen and none inside its bytes.
fn switch(site: Address, from: [u8; CALL_BYTES], to: [u8; CALL_BYTES]) -> Result<(), &'static str> {
    let start = site.value() as u64;
    let inside = |rip: u64| rip > start && rip < start + CALL_BYTES as u64;
    for _ in 0..SWITCH_TRIES {
        let Some(frozen) = patch::freeze() else {
            return Err("freeze");
        };
        if !frozen.threads().all(|(t, _)| t.context(CONTROL).is_some_and(|c| !inside(c.rip()))) {
            frozen.thaw();
            sleep(1);
            continue;
        }
        let result = if site.load_plain::<[u8; CALL_BYTES]>() != from {
            Err("held")
        } else if patch::write_code_checked(site, &to) {
            Ok(())
        } else {
            Err("write")
        };
        frozen.thaw();
        return result;
    }
    Err("busy")
}

/// At the stop, before the posts go back: X4's call back (in one freeze); the next arming tries again.
pub fn restore() {
    if !INSTALLED.load(Ordering::Relaxed) {
        return;
    }
    let site = image::address_in(c_api::native_base(), PVEHK_SCAN_VIEW_SITE);
    let (saved, patched) = (unpack(SAVED.load(Ordering::Relaxed)), unpack(PATCHED.load(Ordering::Relaxed)));
    match switch(site, patched, saved) {
        Ok(()) => {
            INSTALLED.store(false, Ordering::Relaxed);
            set_why(RESTORED);
        }
        Err(why) => set_why(why),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Player 1 (and a run outside every slot's scope) keeps X4's call; slots 2..N answer from their own view.
    #[test]
    fn player_one_keeps_x4s_call_and_slots_answer_from_their_own_view() {
        assert!(!by_slot(0) && !by_slot(1));
        assert!(by_slot(2) && by_slot(PLAYER_SLOTS));
        assert!(!by_slot(PLAYER_SLOTS + 1));
    }

    /// A leak centred 15 m ahead is on the screen; one past an edge is not; one behind the eye never is.
    #[test]
    fn the_centre_passes_and_the_edge_fails() {
        let centre = screen(0.0, 0.0, 15.0);
        assert!(centre[0].to_bits() == 0 && centre[1].to_bits() == 0 && on_screen(centre));
        let near_centre = screen(1.0, -1.0, 15.0);
        assert!(on_screen(near_centre));
        // 15 m ahead: past the side edge at 15 * TAN_X (18.7 m), past the top at 15 * TAN_Y (10.5 m).
        assert!(!on_screen(screen(20.0, 0.0, 15.0)) && !on_screen(screen(-20.0, 0.0, 15.0)));
        assert!(!on_screen(screen(0.0, 11.0, 15.0)) && !on_screen(screen(0.0, -11.0, 15.0)));
        assert!(on_screen(screen(18.0, 0.0, 15.0)) && on_screen(screen(0.0, 10.0, 15.0)));
        // Behind or beside the eye: far off.
        assert!(!on_screen(screen(0.0, 0.0, -15.0)) && !on_screen(screen(0.0, 0.0, 0.0)));
        assert!(!on_screen(screen(0.0, 0.0, f32::NAN)));
    }

    /// Fixed optics only: the same point gives the same bits whatever this PC's camera or window.
    #[test]
    fn the_answer_is_the_same_on_every_pc() {
        let a = screen(3.25, -1.5, 15.0);
        let b = screen(3.25, -1.5, 15.0);
        assert!(a[0].to_bits() == b[0].to_bits() && a[1].to_bits() == b[1].to_bits());
        assert!(magnitude(a[0] - 3.25 / (15.0 * TAN_X)) < 1.0e-6);
    }

    /// The saved and patched call bytes survive their packing.
    #[test]
    fn the_five_bytes_round_trip() {
        let bytes = [0xe8, 0x12, 0x34, 0x56, 0x78];
        assert!(unpack(pack(bytes)) == bytes);
    }
}
