//! Accumulate motion per draw without changing the sampler's category or bin order.
use x4::{Cell, float};

use super::c_api as c;

/// The last slot holds all shares at or above 33/16.
pub const LAST: usize = 33;
/// Camera translation, rotation, zones, distant and near objects, and shots.
pub const COUNT: u32 = 6;

/// C observes the frame counts and reads the peaks in the native fixture.
#[repr(C)]
pub struct Category {
    /// Draws with at least one measurement.
    pub frames: Cell<u64>,
    /// Draws with at least one still object.
    pub still_frames: Cell<u64>,
    /// Measured object draws.
    pub n: Cell<u64>,
    /// Unchanged object draws.
    pub still: Cell<u64>,
    /// Objects moving against the step direction.
    pub back: Cell<u64>,
    /// Progress bins including the overflow bucket.
    pub hist: Cell<[u64; LAST + 1]>,
    /// Accumulated squared progress error.
    pub err2: Cell<f64>,
    /// Largest share since the last full status read.
    pub share_max: Cell<f64>,
    /// Largest translation in metres.
    pub m_max: Cell<f64>,
    /// Largest apparent angle in milliradians.
    pub mrad_max: Cell<f64>,
}

/// Match the sampler's positive comparison even for a nonfinite share.
fn bin(share: f64) -> usize {
    let value = share * 16.0;
    if value >= LAST as f64 {
        LAST
    } else if value > 0.0 {
        float::to_u32_c(value) as usize
    } else {
        0
    }
}

/// Keep the old value on a tie or an unordered comparison.
fn raise(peak: &Cell<f64>, value: f64) {
    if value > peak.get() {
        peak.set(value);
    }
}

impl Category {
    /// Record a single displacement relative to the expected advance.
    pub fn note(&self, share: f64, along: f64, advance: f64, still: bool, metres: f64, mrad: f64) {
        self.n.bump();
        if still {
            self.still.bump();
        }
        if along < -0.02 {
            self.back.bump();
        }
        self.hist.bump_at(bin(share));
        let error = along - advance;
        self.err2.set(self.err2.get() + error * error);
        raise(&self.share_max, share);
        raise(&self.m_max, metres);
        raise(&self.mrad_max, mrad);
    }

    /// Only a complete status read consumes these peaks.
    pub fn clear_peaks(&self) {
        self.mrad_max.set(0.0);
        self.m_max.set(0.0);
        self.share_max.set(0.0);
    }
}

/// Reset the last sample and the category counters only on the transition to armed.
pub fn arm(on: i32) -> bool {
    if on != 0 && on != 1 {
        return false;
    }
    if on != 0 && c::armed.get() == 0 {
        super::state::reset();
        c::clear_categories();
    }
    c::armed.set(on);
    true
}
