//! Sample the local pilot once per capture tick and keep a pending copy for echo checks.
use core::ffi::CStr;

use x4::tls;

use super::c_api as c;
use super::controls_apply;
use super::presence_resolve::present;
use super::record_encode::{encode, quantize};
use super::targets_compute::limits_valid;
use super::types::{ASSIST, BOOST, LOCAL_RING, Packet, Record, TRAVEL, UNMAPPED, WIRE};
use super::x4_needs as game;

/// Leave the device's record alone when there is no target, and flag an unmapped runtime ID.
fn soft_target(record: &mut Record) {
    if let Some(id) = game::soft_target() {
        record.target = c::identity(id);
        if record.target == 0 {
            record.mode |= UNMAPPED;
        }
    }
}

/// Read every processed channel before the throttle, then quantize up to the first nonfinite value.
pub fn native(tick: u64, record: &mut Record) -> Result<(), &'static CStr> {
    let controller = game::player_controller();
    let slots = tls::slot_array();
    *record = Record::default();
    if controller.is_null() {
        return Err(c"no_player_controller");
    }
    let mut values = [0.0; 7];
    for (i, value) in values[..6].iter_mut().enumerate() {
        *value = game::input_channel(controller, i as u32);
    }
    values[6] = game::throttle().ok_or(c"throttle")?;
    for (q, value) in record.q.iter_mut().zip(values) {
        if !value.is_finite() {
            return Err(c"nonfinite");
        }
        *q = quantize(value);
    }
    let time = game::time_at(slots).ok_or(c"tls")?;
    if game::assisted() {
        record.mode |= ASSIST;
    }
    if game::boosting(controller, time) {
        record.mode |= BOOST;
    }
    if game::travelling(controller) {
        record.mode |= TRAVEL;
    }
    for (i, button) in game::triggers().ok_or(c"triggers")?.into_iter().enumerate() {
        if button != 0 {
            record.buttons |= 1 << i;
        }
    }
    soft_target(record);
    record.capture16 = tick as u16;
    Ok(())
}

/// During a menu hold keep only the device's throttle and flight assist.
fn neutral(tick: u64) -> Record {
    let mut record = Record { mode: ASSIST, capture16: tick as u16, ..Record::default() };
    if c::device_armed() != 0 {
        record.q[2] = quantize(c::device_throttle());
        record.q[6] = record.q[2];
    }
    c::count_neutral();
    record
}

/// The native player path may replace the first six axes with stock requests for the current ship.
fn stock(tick: u64, record: &mut Record) -> Result<(), &'static CStr> {
    native(tick, record)?;
    if c::native_hold() != 0 {
        for i in [5, 4, 3, 1, 0] {
            record.q[i] = 0;
        }
        record.buttons = 0;
        c::count_neutral();
        return Ok(());
    }
    record.buttons |= c::fire_buttons();
    if c::capture_requests() != 0 && c::own_slot() >= 1 && c::own_slot() <= c::slot_count.get() {
        let i = c::own_slot() as usize - 1;
        if c::resolved(i) != 0
            && c::is_player(i) != 0
            && !c::slot_agent(i).is_null()
            && let Some(limits) = game::limits(c::slot_agent(i)).filter(limits_valid)
        {
            c::requests(tick, &limits, record);
        }
    }
    Ok(())
}

/// Choose the input provider only after checking whether the slot has its own stock section.
fn sample(tick: u64) -> Result<Record, &'static CStr> {
    let mut record = Record::default();
    if c::native_armed() != 0 && c::native_mode() != 0 {
        stock(tick, &mut record)?;
        return Ok(record);
    }
    if c::native_armed() != 0 && c::own_slot() >= 1 && c::stock.get() & (1 << (c::own_slot() - 1)) != 0 {
        return Err(c"stock_slot");
    }
    let held = if c::native_armed() != 0 { c::native_hold() != 0 } else { controls_apply::ui_hold() };
    if held {
        return Ok(neutral(tick));
    }
    if c::device_armed() != 0 {
        if c::device_capture(tick, &mut record) == 0 {
            return Err(c"device");
        }
        soft_target(&mut record);
        record.capture16 = tick as u16;
    } else {
        native(tick, &mut record)?;
    }
    Ok(record)
}

/// A full local ring refuses after writing and counting the proposal. A duplicate only copies bytes.
pub fn capture(tick: u64, write: impl FnOnce(Packet)) -> Result<(), &'static CStr> {
    let i = tick as usize % LOCAL_RING;
    if c::armed.get() == 0 || tick == 0 {
        return Err(c"not_armed");
    }
    if !present(c::own_slot(), tick) {
        return Err(c"absent");
    }
    if c::local_used(i) != 0 && c::local_capture(i) == tick {
        write(c::local_packet(i));
        return Ok(());
    }
    let record = sample(tick)?;
    let mut packet = Packet::default();
    encode(&record, &mut packet);
    write(packet);
    c::count_capture();
    if c::source.get() == WIRE {
        if c::local_used(i) != 0 && c::local_apply(i) > c::frame_tick.get() {
            return Err(c"local_ring_full");
        }
        c::set_capture(i, tick);
        c::set_apply(i, tick.wrapping_add(u64::from(c::delay.get())));
        c::use_local(i);
        c::save_local(i, &packet);
    }
    Ok(())
}
