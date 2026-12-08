//! view_points_status: one row, byte-identical to the C module's.
use core::sync::atomic::Ordering;

use x4::{Row, bridge};

use crate::latch::{SOURCE_PLAYER, SOURCE_SHIP, SOURCE_SLOTS};
use crate::neighbours::*;
use crate::rows;
use crate::state::*;

const IDS_SIZE: usize = VIEW_MAX * 18 + 2;
const LEVELS_SIZE: usize = VIEW_LEVELS * 21 + 1;
const CALLERS_SIZE: usize = 640;

fn mode_name(mode: i32) -> &'static str {
    match mode {
        VIEW_PLAYERS => "players",
        VIEW_OBSERVE => "observe",
        _ => "off",
    }
}

fn filter_name(mode: i32) -> &'static str {
    match mode {
        1 => "block",
        2 => "observe",
        _ => "off",
    }
}

pub fn status(out: &mut Row<'_>) {
    let fresh = view_tick.get() == bridge::tick();
    let fresh_or_zero = |v: u64| if fresh { v } else { 0 };
    let mut ids = [0u8; IDS_SIZE];
    ids[0] = b'-';
    {
        let count = (view_count.get() as usize).min(VIEW_MAX);
        if count > 0 {
            let mut row = Row::begin(&mut ids);
            for i in 0..count {
                if i != 0 {
                    row.text(",");
                }
                row.hex64(view_ids.at(i));
            }
            row.finish();
        }
    }
    let mut levels = [0u8; LEVELS_SIZE];
    {
        let mut row = Row::begin(&mut levels);
        for i in 1..VIEW_LEVELS {
            if i > 1 {
                row.text("/");
            }
            row.u64(fresh_or_zero(view_frame_levels.at(i)));
        }
        row.finish();
    }
    let mut callers = [0u8; CALLERS_SIZE];
    rows::callers_text(&mut callers);
    let source = match view_source.get() {
        SOURCE_SLOTS => "slots",
        SOURCE_PLAYER => "player",
        SOURCE_SHIP => "ship",
        _ => "none",
    };
    let t = |i: usize| view_trigger_counts.at(i);
    let u = |i: u32| view_ui_counts.at(i as usize);
    let r = out;
    r.text("mode=").text(mode_name(view_mode.get()));
    r.text(" armed=").i32(view_active.load(Ordering::Relaxed));
    r.text(" installed=").i32(view_installed.get());
    r.text(" frame=").u64(if view_tick.get() == u64::MAX { 0 } else { view_tick.get() });
    r.text(" source=").text(source);
    r.text(" viewpoints=").u32(view_count.get());
    r.text(" ids=");
    if view_count.get() != 0 {
        r.chars(&ids);
    } else {
        r.text("-");
    }
    r.text(" calls=").u64(fresh_or_zero(view_frame_calls.get()));
    r.text(" evaluations=").u64(fresh_or_zero(view_frame_evaluations.get()));
    r.text(" levels=").chars(&levels);
    r.text(" differ=").u64(fresh_or_zero(view_frame_differ.get()));
    r.text(" total_calls=").u64(view_calls.get());
    r.text(" total_evaluations=").u64(view_evaluations.get());
    r.text(" total_differ=").u64(view_differ.get());
    r.text(" first_differ=").u64(view_first_differ.get());
    r.text(" refreshes=").u64(view_refreshes.get());
    r.text(" latches=").u64(view_latches.get());
    r.text(" unreadable=").u64(view_unreadable.get());
    r.text(" foreign=").i64(view_foreign.load(Ordering::Relaxed));
    r.text(" restored=").i32(view_restored.get());
    r.text(" stage=").cstr(view_stage.get());
    r.text(" failures=").i64(view_failures.load(Ordering::Relaxed));
    r.text(" triggers=").text(filter_name(view_trigger_mode.get()));
    r.text(":").u64(t(0)).text("/").u64(t(1)).text("/").u64(t(2)).text("/").u64(t(3)).text("/").u64(t(4));
    r.text(" blocked=").u64(view_trigger_blocked.get());
    r.text(" source_mode=").text(if view_source_mode.get() == VIEW_SOURCE_SHIP { "ship" } else { "player" });
    r.text(" ship_misses=").u64(view_ship_misses.get());
    r.text(" cutscene=").u64(t(5)).text("/").u64(t(6)).text("/").u64(t(7)).text("/").u64(t(8));
    r.text(" callers=");
    if view_rows_armed.get() != 0 {
        r.chars(&callers);
    } else {
        r.text("-");
    }
    r.text(" callers_other=").u64(view_caller_other.get());
    r.text(" ui=").text(filter_name(view_ui_mode.get()));
    r.text(":").u64(u(VIEW_UI_PRESENT)).text("/").u64(u(VIEW_UI_VIEW)).text("/").u64(u(VIEW_UI_DISPATCH));
    r.text("/").u64(u(VIEW_UI_RENDER)).text("/").u64(u(VIEW_UI_SLOT6)).text("/").u64(u(VIEW_UI_CAMERA));
    r.text(" ui_blocked=").u64(view_ui_blocked.get());
    r.text(" ui_local=").u64(view_ui_local.get());
    r.text(" mask=").hex32(view_slot_mask.get());
    r.text(" masked=").u64(view_masked.get());
    r.text(" sector_moves=").u64(view_sector_moves.get());
    r.text(" phantoms=").u32(view_extra_count.get()).text("/").u32(view_extra_players.get());
    r.text(" moves=").u64(view_extra_moves.get());
    r.text(" gone=").u64(view_extra_gone.get());
    r.text(" point_floor=").u64(view_point_floors.get());
    r.text(" connect=").i32(crate::sites::connect_installed());
    r.text("/").i64(view_connect_raises.load(Ordering::Relaxed));
    r.text("/").i64(view_connect_calls.load(Ordering::Relaxed));
    r.text(" suits=").u32(view_suits.get());
    r.text(" present=").i32(x4vp_c_view_present());
    r.text(" nobody=").hex32(view_nobody_mask.get()).text("/").u64(view_nobody.get());
}
