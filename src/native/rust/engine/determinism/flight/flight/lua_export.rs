//! Lua: gate.flight, gate.avoidance, gate.nav_probes, gate.flight_faults and gate.flight_fault_row (C's
//! lua/flight_lua.h). The probe calls them on the UI thread: the fixture rows every traced tick, the fault
//! rows as they come.
use x4::data::{component, navigation_agent, navigation_controller, pathing_manager, positional};
use x4::lua::Lua;
use x4::{Address, Row, float, gate, image, math};

use super::c_api;
use super::faults_log;
use super::state::{STATE, sample};
use super::types::{FAULT_RING, OBSTACLES, PROBE_BANK_WORDS, PROBE_BANKS, PROBE_RANGES, Sample};

/// Push the row's first `length` bytes (C's `p_lua_pushlstring(L, out, status_length(&row))`).
fn push_row(lua: &mut Lua, out: &[u8], length: i32) {
    let length = usize::try_from(length).unwrap_or(0).min(out.len());
    lua.push_text(&out[..length]);
}

/// Each word as eight hex digits, one after another.
fn words(row: &mut Row<'_>, values: &[u32]) {
    for &word in values {
        row.append_hex_digits(word, 8);
    }
}

/// The FLIGHT row of `s`.
fn flight_row(row: &mut Row<'_>, s: &Sample) {
    row.u64("tick", s.tick.get())
        .u64("calls", s.calls.get())
        .u64("cheap", s.cheap.get())
        .u64("applied_cheap", s.applied_cheap.get())
        .hex_digits("dt", s.dt.get(), 8)
        .hex64("rng_before", s.rng_before.get())
        .hex64("rng_after", s.rng_after.get());
    row.key("before");
    words(row, &s.before.get());
    row.key("after");
    words(row, &s.after.get());
    row.hex_u64("behaviour", s.behaviour_rva.get());
    row.key("model");
    words(row, &s.model_before.get());
    row.key("limits");
    words(row, &s.agent_limits.get());
    row.key("input");
    words(row, &s.slot_before.get());
    row.key("params");
    words(row, &s.params_before.get());
    row.hex64("time", s.time_bits.get())
        .hex64("tls_time", s.tls_time.get())
        .uint("tls_view", s.tls_view.get());
    row.key("flags");
    row.append_uint(u32::from(s.last_cheap.get()))
        .append_text("/")
        .append_uint(u32::from(s.last_player.get()));
    row.key("seq");
    row.append_u64(s.seq_in.get()).append_text("/").append_u64(s.seq_out.get());
    row.uint("thread", s.thread.get());
    row.key("banks");
    row.append_uint(s.bank_read.get()).append_text("/").append_uint(s.bank_write.get());
    row.hex_u64("slot", s.slot_rel.get());
}

/// gate.flight(actor): fixture ship actor's last steering update, the FLIGHT row; nil when not installed, off
/// the UI thread or not a ship actor.
pub fn flight(lua: &mut Lua) -> i32 {
    let actor = lua.number(1);
    if !STATE.installed.is_set() || !gate::on_frame_thread() || c_api::actor_number_is_ship(actor) == 0 {
        lua.push_nil();
        return 1;
    }
    let s = sample(float::to_u32_c(actor));
    let mut out = [0u8; 8192];
    let length = {
        let mut row = Row::begin(&mut out);
        flight_row(&mut row, s);
        row.length()
    };
    push_row(lua, &out, length);
    1
}

/// gate.avoidance(actor, phase): the obstacles fixture ship actor's update saw, phase 0 before it and 1 after
/// (the AVOIDANCE row); nil when not installed, off the UI thread, not a ship actor or not phase 0 or 1.
pub fn avoidance(lua: &mut Lua) -> i32 {
    let actor = lua.number(1);
    let phase = lua.number(2);
    if !STATE.installed.is_set()
        || !gate::on_frame_thread()
        || c_api::actor_number_is_ship(actor) == 0
        || !(0.0..=1.0).contains(&phase)
        || math::floor(phase) != phase
    {
        lua.push_nil();
        return 1;
    }
    let s = sample(float::to_u32_c(actor));
    let p = float::to_u32_c(phase) as usize;
    let mut out = [0u8; OBSTACLES * 256 + 256];
    let length = {
        let mut row = Row::begin(&mut out);
        row.u64("tick", s.tick.get())
            .uint("phase", p as u32)
            .hex64("time", s.avoidance_time.at(p))
            .uint("count", s.avoidance_count.at(p))
            .u64("failures", STATE.failures.load(x4::Ordering::Relaxed));
        row.key("entries");
        let count = s.avoidance_count.at(p) as usize;
        s.avoidance.with_mut(|phases| {
            for obstacle in &phases[p][..count] {
                words(&mut row, obstacle);
            }
        });
        row.length()
    };
    push_row(lua, &out, length);
    1
}

/// The probe block of fixture ship `actor` (1-based): (the pathing read bank, the 18 ranges, both banks of 18
/// vectors); None when the slot no longer holds its ship or a read fails. Guarded reads, as C's read_local.
fn probes(actor: u32) -> Option<(u32, [u32; PROBE_RANGES], [[u32; PROBE_BANK_WORDS]; 2])> {
    let object = c_api::actor_component(actor - 1);
    if object.is_null() {
        return None;
    }
    if object.offset(component::RUNTIME_ID.offset).read::<u64>()? != c_api::actor_id(actor - 1) {
        return None;
    }
    let controller = object.offset(positional::MOVEMENT_CONTROLLER).read::<Address>()?;
    if controller.is_null() {
        return None;
    }
    let agent = controller.offset(navigation_controller::AGENT).read::<Address>()?;
    if agent.is_null() {
        return None;
    }
    let index = image::address(pathing_manager::global::STATE_BUFFER_INDEX_READ.rva).read::<u32>()?;
    let ranges = agent.offset(navigation_agent::proposed::PROBE).read::<[u32; PROBE_RANGES]>()?;
    let banks = agent.offset(PROBE_BANKS).read::<[[u32; PROBE_BANK_WORDS]; 2]>()?;
    Some((index, ranges, banks))
}

/// gate.nav_probes(actor): fixture ship actor's obstacle probes as the avoidance reads them (the PROBES row):
/// the 18 probe ranges, the read selector and both banks of 18 probe vectors. Read only.
pub fn nav_probes(lua: &mut Lua) -> i32 {
    let actor = lua.number(1);
    let found = if gate::active() && gate::on_frame_thread() && c_api::actor_number_is_ship(actor) != 0 {
        probes(float::to_u32_c(actor))
    } else {
        None
    };
    let Some((index, ranges, banks)) = found else {
        lua.push_nil();
        return 1;
    };
    let mut out = [0u8; 2048];
    let length = {
        let mut row = Row::begin(&mut out);
        row.u64("tick", gate::tick()).uint("read", index);
        row.key("ranges");
        words(&mut row, &ranges);
        for (b, bank) in banks.iter().enumerate() {
            row.key_indexed("bank", b as u32);
            words(&mut row, bank);
        }
        row.length()
    };
    push_row(lua, &out, length);
    1
}

/// gate.flight_faults(): the fault status, or nil.
pub fn flight_faults(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 512];
    let n = if gate::accept_frame_thread() {
        let mut row = Row::begin(&mut out);
        faults_log::status(&mut row)
    } else {
        0
    };
    if n != 0 {
        push_row(lua, &out, n);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.flight_fault_row(index): fault row index of the ring, or nil when there is none yet.
pub fn flight_fault_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 256];
    let mut n = 0;
    if gate::accept_frame_thread()
        && index.is_finite()
        && index >= 0.0
        && index < FAULT_RING as f64
        && math::floor(index) == index
    {
        let mut row = Row::begin(&mut out);
        n = faults_log::fault_row(float::to_u64_c(index), &mut row);
    }
    if n != 0 {
        push_row(lua, &out, n);
    } else {
        lua.push_nil();
    }
    1
}
