//! The scanlog build's rows (diagnostic, read only): what the leak scan routine did for each player, to the debug
//! log and the crash note's file. Nothing is written into X4: no object, no draw, no ID.
//! Rows ('[X4LAN] NATIVE_GATE LEAK_SCAN_<kind> tick=.. slot=..'; slot 1 = player 1's object, 0 = another player):
//!   TRY     in scan mode, at most one per 30 ticks per slot (150 when the nearest leak is beyond 100 m): the verdict
//!           read from what the routine left (no_ship / no_leak / not_ahead / range_or_screen / scanning) and its values;
//!           and the screen test's answer: ' screen=<x>,<y> by=slot|pc' (thousandths, 1000 at an edge; by=slot: the
//!           slot's own view, scan_view.rs; by=pc: X4's call through this PC's camera), ' screen=none' when not reached.
//!   START   the routine's unlock object changed to a leak; FINISH: it changed away (finished or dropped: see EVENT).
//!   REWARD  the roll's hold or a blueprint / research count changed in the run: before -> after for the scanner's own
//!           player object and player 1's object (which library the reward went into).
//!   EVENT   each of the routine's posts: the scope's slot, the source's slot, the event's class (vtable RVA), forwarded.
use core::ffi::c_int;
use core::sync::atomic::{AtomicU64, Ordering};

use x4::data::player;
use x4::float::to_i64_c;
use x4::math::sqrtf;
use x4::{Address, Row};

use super::c_api;
use super::types::PLAYER_SLOTS;

/// U64: the leak being unlocked.
const CANDIDATE: usize = 0x7368;
/// F32: the nearest leak's squared distance (m2), 1e10 none.
const NEAREST: usize = 0x7370;
/// U32: copied from the nearest leak (its kind, raw).
const KIND: usize = 0x7374;
/// Three f32: the nearest leak in the view's frame (z ahead).
const FRAME: usize = 0x7380;
/// F64: the reward roll's hold (player[0xe73]).
const HOLD: usize = 0x7398;
/// F64: when the unlock began.
const STARTED: usize = 0x73a8;
/// I32: 3 = scan mode.
const ACTIVITY: usize = 0x6ab4;
/// U64: the object being unlocked.
const TARGET: usize = 0x8a5f0;
/// The controlled objects: begin, end.
const CONTROLLED: usize = 0x308;
/// Nearer than 100 m (squared): a TRY row every 30 ticks.
const NEAR_D2: f32 = 100.0 * 100.0;
/// Ticks between TRY rows near a leak.
const EVERY_NEAR: u64 = 30;
/// Ticks between TRY rows farther away.
const EVERY_FAR: u64 = 150;
/// Slots 0..=PLAYER_SLOTS.
const SLOTS: usize = PLAYER_SLOTS as usize + 1;
/// One row's bytes.
const LINE: usize = 640;
/// The tick of each slot's last TRY row.
static LAST: [AtomicU64; SLOTS] = [const { AtomicU64::new(0) }; SLOTS];

/// What the routine's fields hold on one player object (and the two libraries' sizes).
#[derive(Clone, Copy, Default)]
pub struct Snap {
    /// The leak being unlocked (0: none).
    candidate: u64,
    /// The nearest leak's squared distance.
    d2: f32,
    /// The nearest leak's kind word (raw).
    kind: u32,
    /// The nearest leak in the view's frame.
    frame: [f32; 3],
    /// The reward roll's hold.
    hold: f64,
    /// When the unlock began (-1: none).
    started: f64,
    /// The activity (3: scan mode).
    activity: i32,
    /// The object being unlocked.
    target: u64,
    /// The controlled objects' count.
    controlled: u64,
    /// The first controlled object's ID.
    ship: u64,
    /// The blueprints in this player object.
    own_blueprints: u64,
    /// The research in this player object.
    own_research: u64,
    /// The blueprints in player 1's object.
    first_blueprints: u64,
    /// The research in player 1's object.
    first_research: u64,
    /// The screen test's answers so far (scan_view.rs): a run that changed it reached the projection.
    view: u64,
}

/// A u64 at `at` in `a` (0 when unreadable).
fn u64_at(a: Address, at: usize) -> u64 {
    if a.is_null() { 0 } else { a.offset(at).read::<u64>().unwrap_or(0) }
}

/// An f32 at `at` in `a` (0 when unreadable).
fn f32_at(a: Address, at: usize) -> f32 {
    if a.is_null() { 0.0 } else { f32::from_bits(a.offset(at).read::<u32>().unwrap_or(0)) }
}

/// The entries of the vector at `at` in `a`.
fn count(a: Address, at: usize, size: u64) -> u64 {
    let (begin, end) = (u64_at(a, at), u64_at(a, at + 8));
    if begin == 0 || end < begin { 0 } else { (end - begin) / size }
}

/// Slot k when a seated slot k owns `player`; 1 for player 1's object; 0 for any other.
pub fn label(player: Address) -> u32 {
    if player.is_null() {
        return 0;
    }
    if let Some(k) = (2..=PLAYER_SLOTS).find(|&k| c_api::seated(k) != 0 && c_api::slot_player(k) == player) {
        return k;
    }
    u32::from(player == c_api::first_player())
}

/// The routine's fields on `player` and both libraries' sizes, before or after a run.
pub fn take(player: Address) -> Snap {
    if player.is_null() {
        return Snap::default();
    }
    let first = c_api::first_player();
    let entry = u64::from(player::proposed::BLUEPRINT_ENTRY_SIZE);
    let research = u64::from(player::proposed::RESEARCH_ENTRY_SIZE);
    let list = (u64_at(player, CONTROLLED), u64_at(player, CONTROLLED + 8));
    Snap {
        candidate: u64_at(player, CANDIDATE),
        d2: f32_at(player, NEAREST),
        kind: player.offset(KIND).read::<u32>().unwrap_or(0),
        frame: [f32_at(player, FRAME), f32_at(player, FRAME + 4), f32_at(player, FRAME + 8)],
        hold: f64::from_bits(u64_at(player, HOLD)),
        started: f64::from_bits(u64_at(player, STARTED)),
        activity: player.offset(ACTIVITY).read::<u32>().unwrap_or(0) as i32,
        target: u64_at(player, TARGET),
        controlled: if list.0 == 0 || list.1 < list.0 { 0 } else { (list.1 - list.0) / 8 },
        ship: if list.0 == 0 || list.1 <= list.0 {
            0
        } else {
            u64_at(Address::new(list.0 as usize).read::<Address>().unwrap_or(Address::new(0)), 8)
        },
        own_blueprints: count(player, player::BLUEPRINTS, entry),
        own_research: count(player, player::RESEARCH, research),
        first_blueprints: count(first, player::BLUEPRINTS, entry),
        first_research: count(first, player::RESEARCH, research),
        view: super::scan_view::answers(),
    }
}

/// The row's length when it fits, else 0 (then nothing is written).
fn done(row: &Row<'_>) -> usize {
    if row.fits() { row.len() } else { 0 }
}

/// Write `n` bytes of `line` to the debug log and the crash note's file.
fn emit(line: &[u8], n: usize) {
    if n != 0 {
        c_api::scanlog_note(line.as_ptr().cast(), n as c_int);
    }
}

/// The row's prefix, kind, tick and slot.
fn head(row: &mut Row<'_>, kind: &str, tick: u64, slot: u32) {
    row.append_text("[X4LAN] NATIVE_GATE LEAK_SCAN_")
        .append_text(kind)
        .append_text(" tick=")
        .append_u64(tick);
    row.append_text(" slot=").append_uint(slot);
}

/// The routine's values as the TRY, START and FINISH rows show them.
fn values(row: &mut Row<'_>, s: &Snap) {
    row.append_text(" leak=").append_hex_u64(s.candidate).append_text(" kind_raw=").append_hex(s.kind);
    row.append_text(" d_m=").append_i64(if s.d2 >= 0.0 && s.d2 < 1.0e9 {
        to_i64_c(f64::from(sqrtf(s.d2)))
    } else {
        -1
    });
    row.append_text(" frame_cm=").append_i64(to_i64_c(f64::from(s.frame[0]) * 100.0));
    row.append_text(",")
        .append_i64(to_i64_c(f64::from(s.frame[1]) * 100.0))
        .append_text(",")
        .append_i64(to_i64_c(f64::from(s.frame[2]) * 100.0));
    row.append_text(" act=").append_int(s.activity);
    row.append_text(" target=").append_hex_u64(s.target);
    row.append_text(" controlled=").append_u64(s.controlled).append_text(" ship=").append_hex_u64(s.ship);
    row.append_text(" started_ms=").append_i64(to_i64_c(s.started * 1000.0));
    row.append_text(" hold_ms=").append_i64(to_i64_c(s.hold * 1000.0));
}

/// Which check stopped the scan, as far as the routine's fields tell it.
fn verdict(s: &Snap, before: &Snap) -> &'static str {
    if s.candidate != 0 && s.candidate == before.candidate {
        "scanning"
    } else if s.controlled == 0 {
        "no_ship"
    } else if s.d2.is_nan() || s.d2 >= 1.0e9 {
        "no_leak"
    } else if s.frame[2] <= 0.0 {
        "not_ahead"
    } else {
        "range_or_screen"
    }
}

/// After the routine's run on `player` (outside any slot scope): the rows the change asks for.
pub fn after(player: Address, before: &Snap) {
    if player.is_null() {
        return;
    }
    let s = take(player);
    let slot = label(player);
    let tick = c_api::scanlog_tick();
    let mut line = [0u8; LINE];
    if s.candidate != before.candidate {
        let kind = if s.candidate != 0 && s.started != before.started {
            "START"
        } else if before.candidate != 0 {
            "FINISH"
        } else {
            "START"
        };
        let mut row = Row::begin(&mut line);
        head(&mut row, kind, tick, slot);
        row.append_text(" from=").append_hex_u64(before.candidate);
        values(&mut row, &s);
        super::scan_view::row_part(&mut row, s.view != before.view);
        row.append_text("\r\n");
        let n = done(&row);
        emit(&line, n);
    }
    let moved = s.hold.to_bits() != before.hold.to_bits()
        || s.own_blueprints != before.own_blueprints
        || s.own_research != before.own_research
        || s.first_blueprints != before.first_blueprints
        || s.first_research != before.first_research;
    if moved {
        let mut line = [0u8; LINE];
        let mut row = Row::begin(&mut line);
        head(&mut row, "REWARD", tick, slot);
        row.append_text(" roll=").append_text(if s.hold.to_bits() != before.hold.to_bits() {
            "made"
        } else {
            "none"
        });
        row.append_text(" hold_ms=").append_i64(to_i64_c(before.hold * 1000.0)).append_text("->");
        row.append_i64(to_i64_c(s.hold * 1000.0));
        row.append_text(" own_bp=")
            .append_u64(before.own_blueprints)
            .append_text("->")
            .append_u64(s.own_blueprints);
        row.append_text(" own_rs=")
            .append_u64(before.own_research)
            .append_text("->")
            .append_u64(s.own_research);
        row.append_text(" p1_bp=")
            .append_u64(before.first_blueprints)
            .append_text("->")
            .append_u64(s.first_blueprints);
        row.append_text(" p1_rs=")
            .append_u64(before.first_research)
            .append_text("->")
            .append_u64(s.first_research);
        row.append_text(" leak=").append_hex_u64(before.candidate).append_text("\r\n");
        let n = done(&row);
        emit(&line, n);
    }
    if s.activity == 3 && (slot as usize) < SLOTS {
        let every = if s.d2 < NEAR_D2 { EVERY_NEAR } else { EVERY_FAR };
        let last = LAST[slot as usize].load(Ordering::Relaxed);
        if last == 0 || tick < last || tick - last >= every {
            LAST[slot as usize].store(tick.max(1), Ordering::Relaxed);
            let mut row = Row::begin(&mut line);
            head(&mut row, "TRY", tick, slot);
            row.append_text(" verdict=").append_text(verdict(&s, before));
            values(&mut row, &s);
            row.append_text(" own_bp=")
                .append_u64(s.own_blueprints)
                .append_text(" p1_bp=")
                .append_u64(s.first_blueprints);
            super::scan_view::row_part(&mut row, s.view != before.view);
            row.append_text("\r\n");
            let n = done(&row);
            emit(&line, n);
        }
    }
}

/// One of the routine's posts (before X4's post runs): who posted, in whose scope, the event's class, forwarded.
pub fn event(source: Address, event: Address, forwarded: bool) {
    let vtable = u64_at(event, 0);
    let base = c_api::native_base().value() as u64;
    let mut line = [0u8; LINE];
    let mut row = Row::begin(&mut line);
    head(&mut row, "EVENT", c_api::scanlog_tick(), label(source));
    row.append_text(" scope=").append_uint(c_api::scope_slot());
    row.append_text(" class=").append_hex_u64(if vtable > base { vtable - base } else { vtable });
    row.append_text(" leak=").append_hex_u64(u64_at(source, CANDIDATE));
    row.append_text(" forwarded=").append_uint(u32::from(forwarded)).append_text("\r\n");
    let n = done(&row);
    emit(&line, n);
}
