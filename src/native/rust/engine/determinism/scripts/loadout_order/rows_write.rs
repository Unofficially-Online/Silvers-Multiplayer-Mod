//! The rows of the window (a generator's result against the stock; a rest loop's division), their text
//! (LOADOUT_ROW), and the LOADOUT_ORDER status row.
use core::sync::atomic::Ordering;

use x4::data::{component, loadout_map_node, x4_tree_node};
use x4::{Address, CText, OwnCells, Row, gate};

use super::c_api::{call_name, detour_name, world_identity_key};
use super::calls_apply::current_container;
use super::maps_read::{read_nodes, read_stock};
use super::names_read::{name_text, read_macro_name};
use super::state::STATE;
use super::types::{CALLS, DETOURS, NODES, RING, ROW_NAME, RowCells, SHOWN, call, row_kind, world_key};

/// The boot phase in which the session's frames are admitted.
const PHASE_ADMITTED: i32 = 3;

/// The kinds of keys a row names, by world_key.
const CLASSES: [&str; 3] = ["saved", "created", "none"];

/// The mode names of the status row, by mode.
const MODES: [&str; 3] = ["off", "observe", "canonical"];

/// The ring, when this tick is in the row window.
fn ring_in_window() -> Option<OwnCells<RowCells, RING>> {
    let ring = STATE.ring.get()?;
    let in_window = STATE.window_to.get() != 0
        && gate::active()
        && gate::boot_phase() == PHASE_ADMITTED
        && gate::tick() >= STATE.window_from.get()
        && gate::tick() <= STATE.window_to.get();
    if in_window { Some(ring) } else { None }
}

/// The next row claimed for `container`: its index, the row cleared, being written (`ready` -1).
fn claim_row(ring: &OwnCells<RowCells, RING>, container: Address, site: usize, kind: u8) -> (i64, &RowCells) {
    let mut runtime = 0u64;
    let mut key = 0u64;
    let mut klass = world_key::NONE;
    if !container.is_null() {
        if let Some(id) = container.offset(component::RUNTIME_ID.offset).read::<u64>() {
            runtime = id;
        }
        if runtime != 0 {
            key = world_identity_key(runtime, &mut klass);
        }
    }
    let index = STATE.rows.fetch_add(1, Ordering::SeqCst);
    let row = &ring.rows()[(index as u64 % RING as u64) as usize];
    row.ready.swap(-1, Ordering::SeqCst);
    row.ptr.set([0; SHOWN]);
    row.amount.set([0; SHOWN]);
    row.stock.set([0; SHOWN]);
    row.name.set([[0; ROW_NAME]; SHOWN]);
    row.tick.set(gate::tick());
    row.key.set(key);
    row.site.set(site as u8);
    row.klass.set(klass as u8);
    row.kind.set(kind);
    row.moved.set(0);
    row.count.set(0);
    row.todo.set(0);
    row.rem.set(0);
    (index, row)
}

/// The first shown macros of `nodes` into the row: address, amount at `amount_at`, stock (generator rows), ID.
fn write_macros(
    row: &RowCells,
    nodes: &[Address; NODES],
    count: usize,
    amount_at: usize,
    container: Option<Address>,
) {
    for (i, &node) in nodes.iter().enumerate().take(count.min(SHOWN)) {
        let macro_object = node.offset(x4_tree_node::KEY).load_plain::<Address>();
        row.ptr.set_at(i, macro_object.value() as u64);
        row.amount.set_at(i, node.offset(amount_at).load_plain::<i32>());
        if let Some(station) = container {
            row.stock.set_at(i, if station.is_null() { 0 } else { read_stock(station, macro_object) });
        }
        let mut name = [0u8; ROW_NAME];
        read_macro_name(macro_object, &mut name);
        row.name.set_at(i, name);
    }
}

/// After a generator, before any relinking: its result against the station's stock, in X4's order (a row of the
/// window only).
pub fn write_out_row(site: usize, container: Address, map: Address) {
    let Some(ring) = ring_in_window() else {
        return;
    };
    let mut nodes = [Address::NULL; NODES];
    let Some(count) = read_nodes(map, &mut nodes) else {
        return;
    };
    let (index, row) = claim_row(&ring, container, site, row_kind::OUT);
    row.count.set(count as u32);
    let amount_at = if site == call::AMMO { x4_tree_node::VALUE } else { loadout_map_node::AMOUNT };
    write_macros(row, &nodes, count, amount_at, Some(container));
    row.ready.swap(index, Ordering::SeqCst);
}

/// A rest loop's division with a remainder, for the generator's container on this thread (a row of the window
/// only).
pub fn write_rest_row(detour: u32, nodes: &[Address; NODES], count: usize, todo: u32, rem: u32, moved: bool) {
    let Some(ring) = ring_in_window() else {
        return;
    };
    let (index, row) = claim_row(&ring, current_container(), CALLS + detour as usize, row_kind::REMAINDER);
    row.count.set(count as u32);
    row.todo.set(todo);
    row.rem.set(rem);
    row.moved.set(u8::from(moved));
    write_macros(row, nodes, count, loadout_map_node::AMOUNT, None);
    row.ready.swap(index, Ordering::SeqCst);
}

/// A row's site name: the call's or the rest loop's (the kept C tables'), "?" past them.
fn site_name(site: usize) -> CText {
    if site < CALLS {
        call_name(site)
    } else if site < CALLS + DETOURS {
        detour_name(site - CALLS)
    } else {
        CText::of(c"?")
    }
}

/// Row `index` of the window (C's ll_row after its first checks: the ring exists, `index` is below `count`).
pub fn write_row(row: &mut Row<'_>, ring: &OwnCells<RowCells, RING>, index: u64, count: i64) -> i32 {
    if count > RING as i64 && index < (count - RING as i64) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let r = &ring.rows()[(index % RING as u64) as usize];
    if r.ready.load(Ordering::SeqCst) != index as i64 {
        return 0;
    }
    row.u64("index", index);
    row.u64("tick", r.tick.get());
    row.text("kind", if r.kind.get() == row_kind::OUT { "out" } else { "remainder" });
    row.ctext("site", site_name(r.site.get() as usize));
    row.text("class", CLASSES[if r.klass.get() < 3 { r.klass.get() as usize } else { 2 }]);
    row.hex64("key", r.key.get());
    row.uint("count", r.count.get());
    row.uint("todo", r.todo.get());
    row.uint("rem", r.rem.get());
    row.uint("moved", u32::from(r.moved.get()));
    row.key("macros");
    for i in 0..SHOWN.min(r.count.get() as usize) {
        row.append_text(if i > 0 { "," } else { "" });
        let name = r.name.at(i);
        if name[0] != 0 {
            row.append_chars(name_text(&name));
        } else {
            row.append_text("?");
        }
        row.append_text(":");
        row.append_int(r.amount.at(i));
        if r.kind.get() == row_kind::OUT {
            row.append_text("/");
            row.append_int(r.stock.at(i));
        }
        row.append_text("@");
        row.append_hex_u64(r.ptr.at(i));
    }
    row.end()
}

/// The LOADOUT_ORDER status row.
pub fn write_status(row: &mut Row<'_>) -> i32 {
    let mode = STATE.mode.get().0;
    let calls = STATE.calls.get();
    row.int("installed", STATE.installed.raw());
    row.text("mode", MODES[if (0..3).contains(&mode) { mode as usize } else { 0 }]);
    row.u64("frame", gate::tick());
    row.key("calls");
    row.append_u64(calls[0]);
    for &count in &calls[1..] {
        row.append_text("/");
        row.append_u64(count);
    }
    row.u64("rests", STATE.rests.get());
    row.u64("moved", STATE.moved.get());
    row.u64("relinked", STATE.relinked.get());
    row.i64("rows", STATE.rows.load(Ordering::SeqCst));
    row.key("window");
    row.append_u64(STATE.window_from.get());
    row.append_text("-");
    row.append_u64(STATE.window_to.get());
    row.int("restored", STATE.restored.raw());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
    row.end()
}
