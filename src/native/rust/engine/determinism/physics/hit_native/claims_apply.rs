//! Apply due hits inside the replay exclusion scope, restoring the simulation RNG even on unwind.
use x4::data::bullet;
use x4::guard::{self, Flow};
use x4::{Address, CText, Cell, lockstep, os};

use super::super::hit_claims::{DOMAIN, Outcome, STAGED_MAX, Staged};
use super::types::Context;
use super::{access_read, c_api, x4_needs};

/// Domain detail "INJ" for the random stream used only during an injected hit.
const INJECTION: u64 = 0x494e4a;

/// Build a local impact frame with identity rotation and the incoming normal in ship axes.
fn impact(point: [i16; 3], forward: [f32; 3], bank: &[f32; 24]) -> ([f32; 16], [f32; 4]) {
    let mut info = [0.0; 16];
    let mut normal = [0.0; 4];
    for i in 0..3 {
        info[i] = f32::from(point[i]) * 0.125;
        info[4 + i * 5] = 1.0;
        let k = 4 * (i + 1);
        normal[i] = -(forward[0] * bank[k] + forward[1] * bank[k + 1] + forward[2] * bank[k + 2]);
    }
    (info, normal)
}

/// Let X4 handle damage first, then count the hit, cancel outstanding events and retire the projectile.
fn inject(context: &Context, info: &[f32; 16], normal: &[f32; 4]) {
    x4_needs::on_hit(context.bullet.get(), context.target.get(), info, normal, context.now);
    let counter = context.bullet.get().offset(bullet::HITS);
    if let Some(hits) = counter.read::<i32>() {
        counter.write(hits.wrapping_add(1));
    }
    x4_needs::cancel(context.bullet.get());
    x4_needs::kill(context.bullet.get(), context.target.get(), context.now);
}

/// Re-read the target bank and use a private seed without advancing the simulation stream.
pub fn apply(context: &Context, staged: &Staged) -> bool {
    if context.bullet.get().is_null() || context.target.get().is_null() {
        return false;
    }
    let Some(bank) = access_read::bank(context.target.get()) else {
        return false;
    };
    let (info, normal) = impact(staged.claim.point, context.forward.get(), &bank);
    let Some(word) = c_api::random_word() else {
        return false;
    };
    let saved = word.get();
    let done = guard::finally_flow(
        || {
            let shot = staged.claim.projectile;
            let slot = u64::from(staged.slot);
            word.set(lockstep::seed(DOMAIN, context.tick, shot, staged.claim.target, slot, INJECTION));
            inject(context, &info, &normal);
            Flow::Done(true)
        },
        |abnormal| {
            let error = os::last_error();
            word.set(saved);
            if abnormal {
                c_api::count_failure();
                c_api::set_stage(CText::of(c"inject_unwound"));
            }
            os::set_last_error(error);
        },
    );
    if done {
        c_api::count_applied();
    }
    done
}

/// A resolved tick's output before formatting the receipt into the caller's buffer.
pub struct Report {
    /// Count of populated outcomes.
    pub count: u32,
    /// Digest returned by the selected claim implementation.
    pub receipt: u64,
    /// Ordered results for this tick.
    pub outcomes: [Outcome; STAGED_MAX],
}

/// Keep the local UI replay phase closed only for the duration of the claim callbacks.
pub fn resolve(tick: u64) -> Option<Report> {
    if c_api::ARMED.get() == 0 {
        return None;
    }
    let context = Context {
        bullet: Cell::new(Address::NULL),
        target: Cell::new(Address::NULL),
        zone: Cell::new(Address::NULL),
        tick,
        forward: Cell::new([0.0; 3]),
        now: access_read::now(),
    };
    let mut report = Report { count: 0, receipt: 0, outcomes: [Outcome::default(); STAGED_MAX] };
    let world = c_api::world(&context);
    c_api::begin_apply();
    report.count = guard::finally(|| c_api::resolve(&world, tick, &mut report), || c_api::finish_apply());
    c_api::add_resolved(report.count);
    c_api::add_receipt(report.receipt);
    c_api::LAST_TICK.set(tick);
    c_api::count_frames();
    Some(report)
}
