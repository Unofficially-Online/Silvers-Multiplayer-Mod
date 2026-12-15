//! The perf line's proof-row counters at the carried step-cut sites, without the rows: the port line
//! writes no proof rows, so every count is dropped and `reference` only runs the original.
//! The calls stay so the cut sites read as on the perf line, where the counters are live.

/// One cut's (absent) proof row.
pub(crate) struct Counter;

/// A timed scope that measures nothing.
pub(crate) struct Timer;

impl Counter {
    /// The cut's mode for its row.
    #[inline(always)]
    pub(crate) fn mode(&self, _value: u32) {}

    /// Work done by the cut.
    #[inline(always)]
    pub(crate) fn add(&self, _count: u64, _ns: u64) {}

    /// Shortcut hits.
    #[inline(always)]
    pub(crate) fn hit(&self, _count: u64) {}

    /// Units of work the cut avoided.
    #[inline(always)]
    pub(crate) fn avoided(&self, _units: u64) {}

    /// The original operation decides the result.
    #[inline(always)]
    pub(crate) fn reference<T>(&self, _sample: bool, original: impl FnOnce() -> T) -> T {
        original()
    }

    /// Never sampled.
    #[inline(always)]
    pub(crate) fn sample(&self) -> Option<Timer> {
        None
    }

    /// A scope that measures nothing.
    #[inline(always)]
    pub(crate) fn time(&self) -> Timer {
        Timer
    }
}

/// Portable math kernel (PM_FAST) and trig cache.
pub(crate) static OWN1: Counter = Counter;
/// Trig cache.
pub(crate) static OWN2: Counter = Counter;
/// Path collection (PATH_COLLECT).
pub(crate) static OWN3: Counter = Counter;
/// Identity step memo (ID_STEP).
pub(crate) static OWN5: Counter = Counter;
/// Plain stamps (PLAIN_STAMPS).
pub(crate) static OWN6: Counter = Counter;
/// Region damage-field delta (REGION_DELTA).
pub(crate) static SC2: Counter = Counter;
/// Move sample slots (move_samples).
pub(crate) static CM3A: Counter = Counter;
