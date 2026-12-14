//! The Lua methods (C's foot_predict_lua.h): gate.foot_predict(mode), gate.foot_predict_rows(),
//! gate.foot_predict_status(), gate.foot_predict_row(cursor).
use x4::Row;
use x4::float::to_u64_c;
use x4::lua::Lua;
use x4::math::floor;

use super::c_api;
use super::predict_arm::{arm, mode_of, rows_arm};
use super::status_write::{row_seq_shown, row_text, status};

/// gate.foot_predict(mode): 'present' | 'observe'; 1 when armed.
pub fn foot_predict(lua: &mut Lua) -> i32 {
    let mode = mode_of(lua.text(1).filter(|text| text.len() == 7));
    let started = c_api::used() != 0;
    lua.push_number(arm(mode, started) as i32 as f64);
    1
}

/// gate.foot_predict_rows(): the per-step rows on.
pub fn foot_predict_rows(lua: &mut Lua) -> i32 {
    let started = c_api::used() != 0;
    lua.push_number(rows_arm(started) as f64);
    1
}

/// gate.foot_predict_status(): the status row (nil off the UI thread).
pub fn foot_predict_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 4096];
    lua.push_status_row(c"foot_predict_status", &mut out, |row| {
        if c_api::accept_ui() != 0 {
            status(row);
            row.end()
        } else {
            0
        }
    });
    1
}

/// gate.foot_predict_row(cursor): the row at the cursor (or the oldest kept) and the next cursor; nil when none.
pub fn foot_predict_row(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 320];
    let cursor = lua.number(1);
    let mut next = 0u64;
    let mut n = 0;
    if c_api::accept_ui() != 0
        && cursor.is_finite()
        && cursor >= 0.0
        && floor(cursor) == cursor
        && let Some(seq) = row_seq_shown(to_u64_c(cursor))
    {
        let mut row = Row::begin(&mut out);
        row_text(&mut row, seq, &mut next);
        n = row.end();
    }
    if n == 0 {
        lua.push_nil();
        return 1;
    }
    lua.push_text(&out[..n as usize]);
    lua.push_number(next as f64);
    2
}
