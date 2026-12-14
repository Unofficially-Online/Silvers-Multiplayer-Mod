//! Move each accepted display sample to the frame time, then apply the displayed ships' displacements.
use x4::{CText, os};

use super::super::render_ahead::types::Ship;
use super::leads_compute::Lead;
use super::state::STATE;
use super::types::{Item, LEAD, PILOT_SLOTS, PROBE, Pose, Vector};
use super::{banks_apply, c_api, control_arm, leads_compute, samples_read};

/// Display-time pilot poses shared by the samples of this frame.
struct Frame {
    /// Unclamped offset in simulation steps.
    offset: f64,
    /// A lead only where the live prediction block matched the pilot.
    pilots: [Option<Lead>; PILOT_SLOTS],
    /// The pilot shown by this client, one-based.
    me: u32,
    /// Local correction and its length when bending is enabled.
    bend: Option<(Lead, f64)>,
    /// Fraction of the previous ahead correction still visible.
    left: f64,
}

/// Resolve the pilots in order, then open the draw before evaluating the frame correction.
fn open(offset: f64) -> Frame {
    let pilots: [Option<Lead>; PILOT_SLOTS] =
        core::array::from_fn(|j| if c_api::mode() == LEAD { leads_compute::pilot(j, offset) } else { None });
    let me = if c_api::slot() >= 1 && c_api::slot() <= PILOT_SLOTS as u32 { c_api::slot() } else { 0 };
    let bend = if c_api::bend_rule() != 0 && me != 0 {
        pilots[me as usize - 1].map(|lead| (lead, c_api::norm(&lead.shift)))
    } else {
        None
    };
    c_api::set_open_thread(os::thread_id());
    c_api::set_open(1);
    let left = if c_api::ahead_count() != 0 { c_api::ahead_left(offset) } else { 0.0 };
    Frame { offset, pilots, me, bend, left }
}

/// The four independent visual corrections selected before revalidating a sample.
struct Corrections {
    /// Source pilot's lead.
    pilot: Option<Lead>,
    /// Local pilot correction for an incoming sample.
    bend: Option<(Lead, f64)>,
    /// Validated source in the ahead table.
    from: Option<&'static Ship>,
    /// Validated destination in the ahead table.
    to: Option<&'static Ship>,
}

/// Test the source and destination independently because the shared display state can change.
fn corrections(frame: &Frame, item: &Item) -> Corrections {
    let pilot = if item.own.get() != 0 && item.zone.get() == c_api::zone() {
        frame.pilots[item.own.get() as usize - 1]
    } else {
        None
    };
    let bend = frame
        .bend
        .filter(|_| item.motion.get() != 0 && item.own.get() != frame.me && item.zone.get() == c_api::zone());
    let from = if c_api::ahead_count() != 0 && item.zone.get() == c_api::zone() && c_api::mode() == LEAD {
        c_api::ahead_at(item.from.get(), item.from_id.get())
    } else {
        None
    };
    let to = if c_api::ahead_count() != 0
        && item.zone.get() == c_api::zone()
        && c_api::mode() == LEAD
        && item.motion.get() != 0
    {
        c_api::ahead_at(item.to.get(), item.to_id.get())
    } else {
        None
    };
    Corrections { pilot, bend, from, to }
}

/// The visual age in steps at the offset, clamped by the caller at the first sample.
fn age(item: &Item, offset: f64) -> f64 {
    c_api::tick().wrapping_sub(item.first.get()) as f64 + offset
}

/// Apply the local source displacement first and the local incoming displacement second.
fn pilots(item: &Item, shift: &Corrections, offset: f64, part: f64, position: &mut Vector) {
    if let Some(lead) = shift.pilot {
        let fade = leads_compute::own_fade(age(item, offset));
        let mut delta = [0.0; 3];
        for j in 0..3 {
            delta[j] = fade * lead.shift[j];
            position[j] += delta[j];
        }
        c_api::set_lead_last(c_api::norm(&delta));
        if c_api::lead_last() > c_api::lead_max() {
            c_api::set_lead_max(c_api::lead_last());
        }
        c_api::bump_own();
    }
    if let Some((lead, length)) = shift.bend
        && part > 0.0
    {
        for (value, delta) in position.iter_mut().zip(lead.shift) {
            *value += part * delta;
        }
        c_api::set_bend_last(part * length);
        if c_api::bend_last() > c_api::bend_max() {
            c_api::set_bend_max(c_api::bend_last());
        }
        c_api::bump_bent();
    }
}

/// Evaluate the destination from a fresh unshifted pose and combine both endpoint changes in one addition.
fn endpoints(
    frame: &Frame,
    item: &Item,
    shift: &Corrections,
    start: &Pose,
    offset: f64,
    part: f64,
    position: &mut Vector,
) {
    if shift.from.is_none() && shift.to.is_none() {
        return;
    }
    let steps = age(item, offset);
    let mut source = [0.0; 3];
    let mut target = [0.0; 3];
    let (mut source_weight, mut target_weight) = (0.0, 0.0);
    if let Some(to) = shift.to {
        let plain = c_api::advance(start, item, offset);
        let relative = core::array::from_fn(|j| plain.t[j] - (to.at.at(j) + frame.offset * to.step.at(j)));
        let velocity = core::array::from_fn(|j| item.dp.at(j) - to.step.at(j));
        target = c_api::ahead_lead(to, frame.offset, frame.left);
        target_weight =
            (1.0 - part) * leads_compute::weight(&relative, &velocity, steps, c_api::norm(&target));
        if target_weight > 0.0 {
            STATE.ahead_to.bump();
        }
    }
    if let Some(from) = shift.from {
        source = c_api::ahead_lead(from, frame.offset, frame.left);
        source_weight = leads_compute::source_fade(steps);
        STATE.ahead_from.bump();
    }
    for j in 0..3 {
        position[j] += source_weight * source[j] + target_weight * target[j];
    }
}

/// Local bending is measured before any displacement is added.
fn local_part(item: &Item, drawn: &Pose, offset: f64, lead: Lead, length: f64) -> f64 {
    let relative = core::array::from_fn(|j| drawn.t[j] - lead.at[j]);
    let velocity = core::array::from_fn(|j| item.dp.at(j) - lead.step[j]);
    leads_compute::weight(&relative, &velocity, age(item, offset), length)
}

/// A correction with no positive weight is a no-op at the step boundary unless another layer contributes.
fn nothing_else(frame: &Frame, shift: &Corrections) -> bool {
    shift.pilot.is_none() && shift.from.is_none() && shift.to.is_none() && frame.offset == 0.0
}

/// Revalidate the object and full pose bytes before substituting a private display block.
fn draw(frame: &Frame, item: &Item) {
    let shift = corrections(frame, item);
    if !(item.motion.get() != 0 && frame.offset != 0.0)
        && shift.pilot.is_none()
        && shift.bend.is_none()
        && shift.from.is_none()
        && shift.to.is_none()
    {
        return;
    }
    let view = c_api::view_cache(item.object.get(), c_api::bank());
    if c_api::live(item.id.get()) != item.object.get() {
        c_api::bump_gone();
        return;
    }
    let Some((block, _)) = samples_read::current(view, item) else {
        c_api::bump_stale();
        return;
    };
    let mut offset = frame.offset;
    let earliest = -(c_api::tick().wrapping_sub(item.first.get()) as f64);
    if offset < earliest {
        offset = earliest;
        c_api::bump_clamped();
    }
    let start = c_api::pose(&item.pose.get());
    let mut drawn = if item.motion.get() != 0 { c_api::advance(&start, item, offset) } else { start };
    let moved = if item.motion.get() != 0 { offset.abs() * c_api::norm(&item.dp.get()) } else { 0.0 };
    let mut part = 0.0;
    if let Some((lead, length)) = shift.bend {
        part = local_part(item, &drawn, offset, lead, length);
        if (part <= 0.0 || part.is_nan()) && nothing_else(frame, &shift) {
            return;
        }
    }
    pilots(item, &shift, offset, part, &mut drawn.t);
    endpoints(frame, item, &shift, &start, offset, part, &mut drawn.t);
    if moved > c_api::disp_max() {
        c_api::set_disp_max(moved);
    }
    let mut shown = item.pose.get();
    c_api::write_pose(&drawn, &mut shown);
    if banks_apply::install(view, block, &shown) {
        c_api::bump_swapped();
    } else {
        c_api::bump_stale();
    }
}

/// Consume the sample window once, opening a scope only for a draw with successful swaps.
pub fn enter() -> bool {
    let window = c_api::window();
    c_api::set_window(0);
    c_api::clear_swaps();
    if window == 0
        || c_api::armed() == 0
        || c_api::active_interlocked() == 0
        || c_api::session_active() == 0
        || c_api::valid() == 0
        || c_api::mode() == PROBE
    {
        return false;
    }
    if c_api::open() != 0 {
        c_api::bump_nested();
        return control_arm::fail(CText::of(c"nested"));
    }
    let start = os::performance_counter();
    let offset = c_api::offset();
    let count = c_api::current_count();
    let items = c_api::generation_items(c_api::generation());
    let frame = open(offset);
    for item in &items[..count as usize] {
        draw(&frame, item);
    }
    STATE.apply.last.set(c_api::us(os::performance_counter().wrapping_sub(start)));
    if c_api::swap_count() == 0 {
        c_api::set_open(0);
        return false;
    }
    c_api::bump_frames();
    c_api::set_stage(CText::of(c"live"));
    true
}
