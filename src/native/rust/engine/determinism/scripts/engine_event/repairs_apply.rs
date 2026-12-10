//! The repair pass: every ship with a pathing agent and a bound controller but no refresh pending gets one.
use x4::data::{
    agent_node, component, navigation_agent, pathing_manager, update_engine_parameters_event, x4_tree_node,
};
use x4::{Address, CText, image, os};

use super::c_api;
use super::ships_check::{controller_bound, refresh_pending};
use super::state::STATE;
use super::trees_walk::node_next;
use super::types::{DUE, NODES_MAX, PERIOD, REPAIR_AFTER, TREE_DEPTH};

/// The slots' pass (each tick of the window, frame thread, no slot scope): a repair at its ticks (C's eev_pass).
pub fn pass_apply(tick: u64, take: u64) {
    if STATE.installed.get() == 0
        || tick < take.wrapping_add(REPAIR_AFTER)
        || !tick.wrapping_sub(take).wrapping_sub(REPAIR_AFTER).is_multiple_of(PERIOD)
        || c_api::scope_slot() != 0
    {
        return;
    }
    let mut now = 0.0;
    if !c_api::time_now(&mut now) {
        STATE.why.set(CText::of(c"time"));
        return;
    }
    let start = os::performance_counter();
    repair_apply(tick, now);
    let end = os::performance_counter();
    let frequency = os::performance_frequency();
    let us =
        if frequency > 0 { (end.wrapping_sub(start).wrapping_mul(1_000_000) / frequency) as u64 } else { 0 };
    if us > STATE.us.get() {
        STATE.us.set(us);
    }
    STATE.passes.set(STATE.passes.get().wrapping_add(1));
}

/// Walk the pathing manager's agents and post the refresh to each bound ship without one (C's eev_repair).
pub fn repair_apply(tick: u64, now: f64) {
    STATE.ships.set(0);
    STATE.missing.set(0);
    STATE.posted.set(0);
    STATE.repair_tick.set(tick);
    let Some(manager) =
        image::read_global::<Address>(&pathing_manager::global::INSTANCE).filter(|&m| m != Address::NULL)
    else {
        STATE.why.set(CText::of(c"manager"));
        return;
    };
    let head = manager.offset(pathing_manager::AGENTS);
    let Some(mut node) = head.offset(x4_tree_node::LEFT).read::<Address>() else {
        STATE.why.set(CText::of(c"tree"));
        return;
    };
    if node == Address::NULL {
        return;
    }
    for _ in 0..TREE_DEPTH {
        match node.offset(x4_tree_node::LEFT).read::<Address>() {
            Some(left) if left != Address::NULL => node = left,
            _ => break,
        }
    }
    let mut n = 0u32;
    while node != head {
        let key = (node != Address::NULL && n < NODES_MAX)
            .then(|| node.offset(agent_node::PATHING_AGENT_NODE_SHIP_ID).read::<u64>())
            .flatten();
        let agent = key.and_then(|_| node.offset(agent_node::PATHING_AGENT_NODE_AGENT).read::<Address>());
        let (Some(key), Some(agent)) = (key, agent) else {
            STATE.why.set(CText::of(c"tree"));
            return;
        };
        ship_repair(agent, key, now);
        node = node_next(node).unwrap_or(Address::NULL);
        n += 1;
    }
}

/// One agent's ship: counted when its ID is the node's key, repaired when it lacks the refresh and is bound.
fn ship_repair(agent: Address, key: u64, now: f64) {
    if agent == Address::NULL {
        return;
    }
    let Some(ship) =
        agent.offset(navigation_agent::COMPONENT).read::<Address>().filter(|&s| s != Address::NULL)
    else {
        return;
    };
    if ship.offset(component::RUNTIME_ID.offset).read::<u64>() != Some(key) {
        return;
    }
    STATE.ships.set(STATE.ships.get().wrapping_add(1));
    // C's `!eev_pending(ship)`: only a readable "no" (an unreadable queue is not repaired).
    if refresh_pending(ship) != Some(false) || !controller_bound(ship) {
        return;
    }
    STATE.missing.set(STATE.missing.get().wrapping_add(1));
    let event = c_api::flight_alloc(update_engine_parameters_event::SIZE as usize);
    if event == Address::NULL {
        return;
    }
    let words = [image::address(update_engine_parameters_event::global::VTABLE.rva).value() as u64, 0, 0];
    for (index, word) in words.into_iter().enumerate() {
        event.offset(index * size_of::<u64>()).store_plain(word);
    }
    c_api::event_post(ship, event, now + DUE);
    STATE.posted.set(STATE.posted.get().wrapping_add(1));
    STATE.all.set(STATE.all.get().wrapping_add(1));
}
