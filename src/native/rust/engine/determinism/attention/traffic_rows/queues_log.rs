//! Queue growth across Zone::Move and the two render queues.
use x4::Address;
use x4::data::{mass_traffic_member, mass_traffic_object};
use x4::lockstep::mix;

use super::c_api as c;
use super::networks_read::Objects;
use super::state::STATE;
use super::types::{OBSERVE, QUEUES};
use super::{views_apply, x4_needs};

/// Why the queue is being sampled.
pub enum Source {
    /// Changes since the preceding sample.
    Outside,
    /// Zone movement's own queue.
    Simulation,
    /// After the pass has seen all views.
    Pass,
}

/// Reset the four queue counters and history. Arrival counts span resets.
pub fn reset() {
    c::outside_count.set(0);
    c::sim_count.set(0);
    c::late_count.set(0);
    c::early_count.set(0);
    STATE.objects.fill(Address::NULL);
    STATE.counts.fill(0);
}

/// Find or claim a history slot, dropping the observation when the table is full.
fn slot(object: Address) -> Option<usize> {
    let hash = mix(object.value() as u64);
    for probe in 0..QUEUES {
        let index = (hash.wrapping_add(probe as u64) % QUEUES as u64) as usize;
        let key = STATE.objects.at(index);
        if key == object {
            return Some(index);
        }
        if STATE.objects.at(index).is_null() {
            STATE.objects.set_at(index, object);
            STATE.counts.set_at(index, 0);
            return Some(index);
        }
    }
    None
}

/// Record only growth, but remember a shrinking queue too.
pub fn note(network: Address, source: Source) {
    for (i, &object) in Objects::read(network).entries().iter().enumerate() {
        let Some(index) = slot(object) else {
            continue;
        };
        let mut value = 0u64;
        c::read_into(object.offset(mass_traffic_object::proposed::PENDING_COUNT), &mut value);
        let now = value as u32;
        if now > STATE.counts.at(index) {
            let site = match source {
                Source::Outside => {
                    c::count_outside();
                    269
                }
                Source::Simulation => {
                    c::count_sim();
                    268
                }
                Source::Pass => {
                    c::count_grown();
                    270
                }
            };
            c::queue_row(site, object, STATE.counts.at(index), now, i as u32);
        }
        STATE.counts.set_at(index, now);
    }
}

/// Sample either side of the native simulation call.
pub fn simulate(network: Address, zone: Address) {
    c::count_call(c::SIM);
    note(network, Source::Outside);
    c::simulate(network, zone);
    note(network, Source::Simulation);
}

/// Call the native member test before deciding whether the early queue may write.
pub fn tracked(member: Address, entry: Address, header: Address) -> i8 {
    let tracked = x4_needs::tracked(member);
    if tracked == 0 || entry != header {
        return tracked;
    }
    let ours = views_apply::ours();
    let mut id = 0u64;
    c::read_into(member.offset(mass_traffic_member::proposed::ID), &mut id);
    if !ours {
        c::count_early();
    }
    c::note_early(u32::from(ours));
    c::queue_row(266, x4_needs::owner(header), id as u32, if ours { 2 } else { 1 }, 0);
    if views_apply::skip(ours) { 0 } else { tracked }
}

/// The late queue returns its header in an observe pass, without calling the native insert.
pub fn suppress_late(tree: Address, record: Address) -> bool {
    c::count_call(c::LATE);
    let ours = views_apply::ours();
    if !ours {
        c::count_late();
    }
    c::note_late(u32::from(ours));
    let mut id = 0u64;
    if !record.is_null() {
        c::read_into(record, &mut id);
    }
    c::queue_row(267, x4_needs::owner(tree), id as u32, if ours { 2 } else { 0 }, 0);
    ours && c::mode.get() == OBSERVE
}
