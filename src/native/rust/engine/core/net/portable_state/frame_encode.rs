//! Encode one canonical fixture without serializing any C padding or native references.
use super::types::{ACTORS, Actor, COVERAGE, Frame, ROW_SIZE};
use super::values_write::{Writer, finite64};

/// Validate a ship before writing the first byte of its canonical row.
pub fn actor(ship: &Actor, out: &mut [u8]) -> usize {
    if ship.saved == 0
        || !(1..=ACTORS as u16).contains(&ship.fixture_slot)
        || ship.present != 1
        || ship.kind != 1
        || ship.controller != 1
        || ship.coverage != COVERAGE
        || !finite64(ship.hull, true)
    {
        return 0;
    }
    let mut row = Writer::new(out);
    row.append(b"X4P1ROW\0");
    row.integer(ship.saved, 8);
    row.integer(u64::from(ship.fixture_slot), 2);
    row.integer(u64::from(ship.present), 1);
    row.integer(u64::from(ship.kind), 1);
    row.integer(u64::from(ship.controller), 1);
    row.integer(u64::from(ship.coverage), 4);
    row.identifier(|i| ship.macro_name[i]);
    row.identifier(|i| ship.owner[i]);
    row.integer(ship.parent, 8);
    row.integer(ship.hull, 8);
    row.bank(&ship.active);
    row.bank(&ship.other);
    row.finish()
}

/// A receipt must account for every call and return through the current tick.
fn current(frame: &Frame) -> bool {
    frame.tick <= 120
        && frame.calls == frame.tick
        && frame.returns == frame.tick
        && frame.receipt_tick == frame.tick
        && frame.commands[0] == 0
        && frame.commands[1] == 0
        && finite64(frame.game, true)
}

/// Rows follow strictly increasing saved IDs and cover the fixture slots exactly once.
pub fn encode(frame: &Frame, out: &mut [u8]) -> usize {
    if !current(frame) {
        return 0;
    }
    let mut writer = Writer::new(out);
    writer.append(b"X4P1FRM\0");
    writer.append(&frame.contract);
    writer.integer(frame.tick, 8);
    writer.integer(frame.game, 8);
    writer.integer(frame.calls, 8);
    writer.integer(frame.returns, 8);
    writer.integer(frame.receipt_tick, 8);
    writer.integer(u64::from(frame.commands[0]), 4);
    writer.integer(u64::from(frame.commands[1]), 4);
    writer.integer(ACTORS as u64, 2);
    let mut slots = 0_u32;
    for (i, ship) in frame.actors.iter().enumerate() {
        if i != 0 && frame.actors[i - 1].saved >= ship.saved {
            return 0;
        }
        let mut row = [0; ROW_SIZE];
        let length = actor(ship, &mut row);
        if length == 0 {
            return 0;
        }
        let mask = 1 << (ship.fixture_slot - 1);
        if slots & mask != 0 {
            return 0;
        }
        slots |= mask;
        writer.integer(length as u64, 2);
        writer.append(&row[..length]);
    }
    if slots == (1 << ACTORS) - 1 { writer.finish() } else { 0 }
}
