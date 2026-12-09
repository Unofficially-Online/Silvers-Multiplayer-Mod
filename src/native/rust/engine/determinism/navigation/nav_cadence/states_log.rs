//! The state rows: every change of a fixture's or watched ship's refresh state (enables and deadlines of both
//! blocks), its attention, main physics body and zone scene, and its flight behaviour with two flags, after each
//! upkeep call. The probe block is the pathing Agent's avoidance block. Upkeep thread (the UI thread).
use x4::data::image as image_facts;
use x4::data::{
    component, destructible, navigation_agent, navigation_controller, physics_body_record, physics_scene,
    zone,
};
use x4::{Address, Ordering, gate, image};

use super::c_api;
use super::state::STATE;
use super::types::{
    ACTOR_CAPACITY, AVOID_UNREADABLE, BEHAVIOUR_UNREADABLE, RING, ROLE_UNREADABLE, RingRow, SampleCells,
    ShipState, WATCH, ZONE_DEPTH,
};

/// A physics scene's role: 0 none, 1 the Main scene, 2 another scene, 3 unreadable (C's nav_cadence_scene_role).
fn scene_role(scene: usize) -> u8 {
    if scene == 0 {
        return 0;
    }
    match image::read_global::<usize>(&physics_scene::global::MAIN) {
        None => ROLE_UNREADABLE,
        Some(main) => {
            if scene == main {
                1
            } else {
                2
            }
        }
    }
}

/// The Agent's avoidance flags and flight behaviour into `out` (vtable RVA: 0 none, BEHAVIOUR_UNREADABLE when
/// unreadable or outside the image; avoid = flag +0xf5c | +0xf5d << 1, AVOID_UNREADABLE when unreadable).
fn read_agent(controller: Address, out: &mut ShipState) {
    out.behaviour = BEHAVIOUR_UNREADABLE;
    out.avoid = AVOID_UNREADABLE;
    let Some(agent) = controller.offset(navigation_controller::AGENT).read::<usize>() else {
        return;
    };
    if agent == 0 {
        return;
    }
    let agent = Address::new(agent);
    if let Some(flags) = agent.offset(navigation_agent::proposed::AVOID_FLAGS).read::<[u8; 2]>() {
        out.avoid = u8::from(flags[0] != 0) | (u8::from(flags[1] != 0) << 1);
    }
    let Some(behaviour) = agent.offset(navigation_agent::FLIGHT_MODEL).read::<usize>() else {
        return;
    };
    if behaviour == 0 {
        out.behaviour = 0;
        return;
    }
    if let Some(vtable) = Address::new(behaviour).read::<usize>() {
        let end = image::address(image_facts::rva::END).value();
        if vtable >= c_api::image_base().value() && vtable < end {
            out.behaviour = image::rva900_of(Address::new(vtable)) as u32;
        }
    }
}

/// The main physics body's scene role (ship +0x260's record, its scene): 0 no record, 3 unreadable.
fn read_body(ship: Address) -> u8 {
    let Some(record) = ship.offset(destructible::PHYSICS_RECORDS).read::<usize>() else {
        return ROLE_UNREADABLE;
    };
    if record == 0 {
        return 0;
    }
    match Address::new(record).offset(physics_body_record::proposed::SCENE).read::<usize>() {
        Some(scene) => scene_role(scene),
        None => ROLE_UNREADABLE,
    }
}

/// The scene role of the ship's zone (the first ancestor that IsClass zone; its scene by Zone slot 943, a pure
/// getter); 3 when no zone is found within ZONE_DEPTH parents or a read fails.
fn read_zone_scene(ship: Address) -> u8 {
    let mut p = ship.value();
    let mut depth = 0;
    while p != 0 && depth < ZONE_DEPTH {
        let Some(object) = Address::new(p).component() else {
            break;
        };
        let Some(is_zone) = object.is_class(zone::CLASS_ZONE as i32) else {
            break;
        };
        if is_zone {
            if let Some(scene) = c_api::physics_scene_of(object) {
                return scene_role(scene);
            }
            break;
        }
        match Address::new(p).offset(component::PARENT.offset).read::<usize>() {
            Some(parent) => p = parent,
            None => break,
        }
        depth += 1;
    }
    ROLE_UNREADABLE
}

/// A controller's refresh state after a call, from the sample `a` read after it (C's nav_cadence_fixture_state).
pub fn read_state(controller: Address, a: &SampleCells) -> ShipState {
    let mut out = ShipState::ZERO;
    out.tick = gate::tick();
    out.params = a.params.get();
    out.probe = a.probe.get();
    out.params_on = a.params_on.get();
    out.probe_on = a.probe_on.get();
    out.attention = -1;
    out.probe_present = u8::from(
        controller.offset(navigation_controller::PROBE).read::<usize>().is_some_and(|probe| probe != 0),
    );
    read_agent(controller, &mut out);
    let ship = controller.offset(navigation_controller::OWNER).read::<usize>().unwrap_or(0);
    if ship == 0 {
        out.body = ROLE_UNREADABLE;
        out.zone_scene = ROLE_UNREADABLE;
        return out;
    }
    let ship = Address::new(ship);
    out.attention = ship.offset(component::ATTENTION.offset).read::<i32>().unwrap_or(-1);
    out.body = read_body(ship);
    out.zone_scene = read_zone_scene(ship);
    out
}

/// Two states equal in every field a row shows (deadlines by their bits). C's nav_cadence_state_same.
pub fn state_same(a: &ShipState, b: &ShipState) -> bool {
    a.params_on == b.params_on
        && a.probe_on == b.probe_on
        && a.probe_present == b.probe_present
        && a.params.to_bits() == b.params.to_bits()
        && a.probe.to_bits() == b.probe.to_bits()
        && a.attention == b.attention
        && a.body == b.body
        && a.zone_scene == b.zone_scene
        && a.behaviour == b.behaviour
        && a.avoid == b.avoid
}

/// One row into the ring at the next index (C's nav_cadence_push).
pub fn log_row(actor: u32, saved: u64, now: &ShipState) {
    let index = STATE.rows.count.fetch_add(1, Ordering::SeqCst);
    let at = ((index as u64) % RING as u64) as usize;
    STATE.rows.ring.set_at(at, RingRow { actor, saved, state: *now });
}

/// A fixture actor's row when its state changed (C's nav_cadence_fixture_row).
pub fn log_fixture(controller: Address, a: &SampleCells, actor: u32) {
    if actor < 1 || actor as usize > ACTOR_CAPACITY {
        return;
    }
    let slot = actor as usize - 1;
    let now = read_state(controller, a);
    if STATE.rows.seen.at(slot) != 0 && state_same(&now, &STATE.rows.last.at(slot)) {
        return;
    }
    STATE.rows.seen.set_at(slot, 1);
    STATE.rows.last.set_at(slot, now);
    log_row(actor, 0, &now);
}

/// A watched non-fixture ship's row when its state changed, by the saved ID of the controller's ship (C's
/// nav_cadence_watch_row).
pub fn log_watched(controller: Address, a: &SampleCells) {
    let rows = &STATE.rows;
    if rows.watch_count.get() == 0 {
        return;
    }
    let Some(ship) = controller.offset(navigation_controller::OWNER).read::<usize>() else {
        return;
    };
    if ship == 0 {
        return;
    }
    let Some(runtime) = Address::new(ship).offset(component::RUNTIME_ID.offset).read::<u64>() else {
        return;
    };
    let saved = c_api::world_identity_lookup(runtime);
    if saved == 0 {
        return;
    }
    for i in 0..rows.watch_count.get() as usize {
        if rows.watch_ids.at(i) == saved {
            let now = read_state(controller, a);
            if rows.watch_seen.at(i) != 0 && state_same(&now, &rows.watch_last.at(i)) {
                return;
            }
            rows.watch_seen.set_at(i, 1);
            rows.watch_last.set_at(i, now);
            log_row(0, saved, &now);
            return;
        }
    }
}

/// One more watched ship by its saved ID (UI thread); true when it is (or already was) watched. C's
/// nav_cadence_watch_add.
pub fn set_watched(saved: u64) -> bool {
    let rows = &STATE.rows;
    let count = rows.watch_count.get();
    if saved == 0 || count as usize >= WATCH || !gate::on_frame_thread() {
        return false;
    }
    if (0..count as usize).any(|i| rows.watch_ids.at(i) == saved) {
        return true;
    }
    rows.watch_ids.set_at(count as usize, saved);
    rows.watch_count.set(count + 1);
    true
}
