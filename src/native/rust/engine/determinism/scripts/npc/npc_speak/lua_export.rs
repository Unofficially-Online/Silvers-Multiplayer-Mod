//! The Lua methods: gate.npc_speak(0 | n), npc_enqueue(0 | n), npc_finish(0 | n), npc_ready(0 | n),
//! npc_deadline(0 | n) (0: the rows waiting, n: row n) and their _clear() (UI thread); gate.speech_time(),
//! speech_time_status(), speech_time_row(index).
use x4::lua::Lua;
use x4::{Row, float, math, os};

use super::c_api;
use super::speech_time_arm::speech_time_arm;
use super::state::STATE;
use super::time_status_write::{published_read, row_write, status_write};

/// The first Lua number past the integers a double holds exactly (2^53).
const INDEX_LIMIT: f64 = 9_007_199_254_740_992.0;

/// Argument 1 as a row ordinal for a table of `count` rows on the UI thread: Some(0) asks for the count, Some(n) row
/// n (1-based, at most `count`), None pushes nil (C's checks of every npc_* drain).
fn ordinal_arg(lua: &Lua, count: u32) -> Option<u32> {
    let ordinal = lua.number(1);
    if os::thread_id() != c_api::ui_thread()
        || !ordinal.is_finite()
        || ordinal < 0.0
        || math::floor(ordinal) != ordinal
        || ordinal > f64::from(count)
    {
        return None;
    }
    Some(float::to_u32_c(ordinal))
}

/// A drain's answer: the count for ordinal 0, the row written by `write` for row `ordinal - 1`, nil otherwise.
fn drain(lua: &mut Lua, count: u32, out: &mut [u8], write: impl FnOnce(usize, &mut Row<'_>)) -> i32 {
    match ordinal_arg(lua, count) {
        None => lua.push_nil(),
        Some(0) => lua.push_number(f64::from(count)),
        Some(ordinal) => {
            let length = {
                let mut row = Row::begin(out);
                write(ordinal as usize - 1, &mut row);
                row.length()
            };
            let n = usize::try_from(length).unwrap_or(0).min(out.len());
            lua.push_text(&out[..n]);
        }
    }
    1
}

/// A drain's clear: the count to 0 on the UI thread (1), else 0.
fn clear(lua: &mut Lua, count: &x4::Cell<u32>) -> i32 {
    let ok = os::thread_id() == c_api::ui_thread();
    if ok {
        count.set(0);
    }
    lua.push_flag(ok);
    1
}

/// A row of `n` bytes in `out`, or nil for 0.
fn push_row(lua: &mut Lua, out: &[u8], n: i32) {
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
}

/// Argument `at` as a row index: a finite whole number in [0, 2^53) (the gate's lua_index_arg).
fn index_arg(lua: &Lua, at: i32) -> Option<u64> {
    let value = lua.number(at);
    if !value.is_finite() || !(0.0..INDEX_LIMIT).contains(&value) || math::floor(value) != value {
        return None;
    }
    Some(float::to_u64_c(value))
}

/// gate.npc_speak(0 | n): the NPC_SPEAK rows waiting, or row n (state .. start as "before/after").
pub fn npc_speak(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1024];
    drain(lua, STATE.speak.count.get(), &mut out, |i, row| {
        let s = STATE.speak.samples.at(i);
        row.u64("tick", s.tick)
            .u64("ordinal", s.ordinal)
            .u64("action", s.action)
            .u64("exec", s.exec)
            .hex64("saved", s.saved)
            .hex64("entity", s.entity)
            .hex_u64("caller", s.caller)
            .hex64("clock", s.clock);
        row.key("state").append_uint(s.a.state).append_text("/").append_uint(s.b.state);
        row.key("handle").append_hex(s.a.handle).append_text("/").append_hex(s.b.handle);
        row.key("page").append_uint(s.a.page).append_text("/").append_uint(s.b.page);
        row.key("line").append_uint(s.a.line).append_text("/").append_uint(s.b.line);
        row.key("duration").append_hex64(s.a.duration).append_text("/").append_hex64(s.b.duration);
        row.key("start").append_hex64(s.a.start).append_text("/").append_hex64(s.b.start);
        row.key("rng").append_hex64(s.before).append_text("/").append_hex64(s.after);
        row.u64("enqueue", s.enqueue).u64("origin", s.origin);
    })
}

/// gate.npc_speak_clear()
pub fn npc_speak_clear(lua: &mut Lua) -> i32 {
    clear(lua, &STATE.speak.count)
}

/// gate.npc_enqueue(0 | n): the NPC_ENQUEUE rows waiting, or row n (its line IDs as page/line pairs).
pub fn npc_enqueue(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 2048];
    drain(lua, STATE.enqueue.count.get(), &mut out, |i, row| {
        let s = STATE.enqueue.samples.at(i);
        row.u64("tick", s.tick)
            .u64("ordinal", s.ordinal)
            .u64("action", s.action)
            .u64("exec", s.exec)
            .hex64("saved", s.saved)
            .int("priority", s.priority)
            .uint("interrupt", s.interrupt);
        row.key("recipients").append_hex64(s.recipients[0]).append_text("/").append_hex64(s.recipients[1]);
        row.hex("flags", s.flags).uint("count", s.count).uint("result", s.result);
        row.key("rng").append_hex64(s.before).append_text("/").append_hex64(s.after);
        row.key("lines");
        if s.count == 0 {
            row.append_text("-");
        }
        for (i, line) in s.lines.iter().take(s.count as usize).enumerate() {
            row.append_text(if i != 0 { "," } else { "" })
                .append_hex_digits(line[0], 8)
                .append_text("/")
                .append_hex_digits(line[1], 8);
        }
    })
}

/// gate.npc_enqueue_clear()
pub fn npc_enqueue_clear(lua: &mut Lua) -> i32 {
    clear(lua, &STATE.enqueue.count)
}

/// gate.npc_finish(0 | n): the NPC_FINISH rows waiting, or row n.
pub fn npc_finish(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1024];
    drain(lua, STATE.finish.count.get(), &mut out, |i, row| {
        let s = STATE.finish.samples.at(i);
        row.u64("tick", s.tick)
            .u64("ordinal", s.ordinal)
            .u64("enqueue", s.enqueue)
            .u64("origin", s.origin)
            .hex64("saved", s.saved)
            .hex_u64("caller", s.caller)
            .uint("interrupted", s.interrupted)
            .uint("audio", s.audio)
            .uint("state", s.state.state)
            .hex("handle", s.state.handle)
            .uint("page", s.state.page)
            .uint("line", s.state.line)
            .hex64("duration", s.state.duration)
            .hex64("start", s.state.start)
            .hex64("clock", s.clock);
        row.key("flags")
            .append_uint(s.flags[0])
            .append_text("/")
            .append_uint(s.flags[1])
            .append_text("/")
            .append_uint(s.flags[2]);
        row.key("rng").append_hex64(s.before).append_text("/").append_hex64(s.after);
    })
}

/// gate.npc_finish_clear()
pub fn npc_finish_clear(lua: &mut Lua) -> i32 {
    clear(lua, &STATE.finish.count)
}

/// gate.npc_ready(0 | n): the NPC_READY rows waiting, or row n.
pub fn npc_ready(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 768];
    drain(lua, STATE.ready.count.get(), &mut out, |i, row| {
        let s = STATE.ready.samples.at(i);
        row.u64("tick", s.tick)
            .u64("ordinal", s.ordinal)
            .u64("enqueue", s.enqueue)
            .u64("origin", s.origin)
            .hex64("saved", s.saved)
            .u64("start_event", s.start_event)
            .u64("generation", s.generation)
            .uint("page", s.page)
            .uint("line", s.line)
            .hex64("duration", s.duration)
            .hex64("estimate", s.estimate)
            .hex64("start", s.start)
            .hex64("clock", s.clock)
            .uint("repeat", s.repeat);
    })
}

/// gate.npc_ready_clear()
pub fn npc_ready_clear(lua: &mut Lua) -> i32 {
    clear(lua, &STATE.ready.count)
}

/// gate.npc_deadline(0 | n): the experiment's NPC_DEADLINE rows waiting, or row n.
pub fn npc_deadline(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 768];
    drain(lua, STATE.deadline.count.get(), &mut out, |i, row| {
        let s = STATE.deadline.samples.at(i);
        row.u64("tick", s.tick)
            .u64("ordinal", s.ordinal)
            .u64("enqueue", s.enqueue)
            .u64("origin", s.origin)
            .hex64("saved", s.saved)
            .uint("page", s.page)
            .uint("line", s.line)
            .hex64("duration", s.duration)
            .hex64("start", s.start)
            .hex64("clock", s.clock)
            .uint("early", s.early);
    })
}

/// gate.npc_deadline_clear()
pub fn npc_deadline_clear(lua: &mut Lua) -> i32 {
    clear(lua, &STATE.deadline.count)
}

/// gate.speech_time(): arm speech on the game clock (1 / 0).
pub fn speech_time(lua: &mut Lua) -> i32 {
    lua.push_flag(speech_time_arm());
    1
}

/// gate.speech_time_status(): the SPEECH_TIME row, nil when refused.
pub fn speech_time_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 384];
    let n = if c_api::accept_ui() {
        let mut row = Row::begin(&mut out);
        status_write(&mut row);
        row.end()
    } else {
        0
    };
    push_row(lua, &out, n);
    1
}

/// gate.speech_time_row(index): one SPEECH_TIME row, nil for none.
pub fn speech_time_row(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 384];
    let n = if c_api::accept_ui()
        && let Some(index) = index_arg(lua, 1)
    {
        let published = published_read();
        if index as i64 >= published {
            0
        } else {
            let mut row = Row::begin(&mut out);
            row_write(index, published, &mut row);
            row.end()
        }
    } else {
        0
    };
    push_row(lua, &out, n);
    1
}
