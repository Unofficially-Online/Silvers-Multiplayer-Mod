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
                    row.append_text(",");
                }
                row.append_hex_u64(view_ids.at(i));
            }
            row.finish();
        }
    }
    let mut levels = [0u8; LEVELS_SIZE];
    {
        let mut row = Row::begin(&mut levels);
        for i in 1..VIEW_LEVELS {
            if i > 1 {
                row.append_text("/");
            }
            row.append_u64(fresh_or_zero(view_frame_levels.at(i)));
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
    r.append_text("mode=").append_text(mode_name(view_mode.get()));
    r.append_text(" armed=").append_int(view_active.load(Ordering::Relaxed));
    r.append_text(" installed=").append_int(view_installed.get());
    r.append_text(" frame=").append_u64(if view_tick.get() == u64::MAX { 0 } else { view_tick.get() });
    r.append_text(" source=").append_text(source);
    r.append_text(" viewpoints=").append_uint(view_count.get());
    r.append_text(" ids=");
    if view_count.get() != 0 {
        r.append_chars(&ids);
    } else {
        r.append_text("-");
    }
    r.append_text(" calls=").append_u64(fresh_or_zero(view_frame_calls.get()));
    r.append_text(" evaluations=").append_u64(fresh_or_zero(view_frame_evaluations.get()));
    r.append_text(" levels=").append_chars(&levels);
    r.append_text(" differ=").append_u64(fresh_or_zero(view_frame_differ.get()));
    r.append_text(" total_calls=").append_u64(view_calls.get());
    r.append_text(" total_evaluations=").append_u64(view_evaluations.get());
    r.append_text(" total_differ=").append_u64(view_differ.get());
    r.append_text(" first_differ=").append_u64(view_first_differ.get());
    r.append_text(" refreshes=").append_u64(view_refreshes.get());
    r.append_text(" latches=").append_u64(view_latches.get());
    r.append_text(" unreadable=").append_u64(view_unreadable.get());
    r.append_text(" foreign=").append_i64(view_foreign.load(Ordering::Relaxed));
    r.append_text(" restored=").append_int(view_restored.get());
    r.append_text(" stage=").append_ctext(x4::CText::from_c(view_stage.get()));
    r.append_text(" failures=").append_i64(view_failures.load(Ordering::Relaxed));
    r.append_text(" triggers=").append_text(filter_name(view_trigger_mode.get()));
    r.append_text(":")
        .append_u64(t(0))
        .append_text("/")
        .append_u64(t(1))
        .append_text("/")
        .append_u64(t(2))
        .append_text("/")
        .append_u64(t(3))
        .append_text("/")
        .append_u64(t(4));
    r.append_text(" blocked=").append_u64(view_trigger_blocked.get());
    r.append_text(" source_mode=").append_text(if view_source_mode.get() == VIEW_SOURCE_SHIP {
        "ship"
    } else {
        "player"
    });
    r.append_text(" ship_misses=").append_u64(view_ship_misses.get());
    r.append_text(" cutscene=")
        .append_u64(t(5))
        .append_text("/")
        .append_u64(t(6))
        .append_text("/")
        .append_u64(t(7))
        .append_text("/")
        .append_u64(t(8));
    r.append_text(" callers=");
    if view_rows_armed.get() != 0 {
        r.append_chars(&callers);
    } else {
        r.append_text("-");
    }
    r.append_text(" callers_other=").append_u64(view_caller_other.get());
    r.append_text(" ui=").append_text(filter_name(view_ui_mode.get()));
    r.append_text(":")
        .append_u64(u(VIEW_UI_PRESENT))
        .append_text("/")
        .append_u64(u(VIEW_UI_VIEW))
        .append_text("/")
        .append_u64(u(VIEW_UI_DISPATCH));
    r.append_text("/")
        .append_u64(u(VIEW_UI_RENDER))
        .append_text("/")
        .append_u64(u(VIEW_UI_SLOT6))
        .append_text("/")
        .append_u64(u(VIEW_UI_CAMERA));
    r.append_text(" ui_blocked=").append_u64(view_ui_blocked.get());
    r.append_text(" ui_local=").append_u64(view_ui_local.get());
    r.append_text(" mask=").append_hex(view_slot_mask.get());
    r.append_text(" masked=").append_u64(view_masked.get());
    r.append_text(" sector_moves=").append_u64(view_sector_moves.get());
    r.append_text(" phantoms=")
        .append_uint(view_extra_count.get())
        .append_text("/")
        .append_uint(view_extra_players.get());
    r.append_text(" moves=").append_u64(view_extra_moves.get());
    r.append_text(" gone=").append_u64(view_extra_gone.get());
    r.append_text(" point_floor=").append_u64(view_point_floors.get());
    r.append_text(" connect=").append_int(crate::sites::connect_installed());
    r.append_text("/").append_i64(view_connect_raises.load(Ordering::Relaxed));
    r.append_text("/").append_i64(view_connect_calls.load(Ordering::Relaxed));
    r.append_text(" suits=").append_uint(view_suits.get());
    r.append_text(" present=").append_int(x4vp_c_view_present());
    r.append_text(" nobody=")
        .append_hex(view_nobody_mask.get())
        .append_text("/")
        .append_u64(view_nobody.get());
}
