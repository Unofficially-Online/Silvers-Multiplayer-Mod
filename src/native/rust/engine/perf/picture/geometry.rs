//! Value-only camera, scene and HUD preparation. No object lookup, GPU handle, simulation clock
//! or render callback is available to this computation.
use x4::math;

/// Source pose from a completed step. Translation first, then three local axes. Skip padding.
pub(super) type Raw = [f32; 16];

/// The identity stays paired with its pose, including when table order changes.
#[derive(Clone, Copy)]
pub(super) struct Sample {
    /// Zero is reserved for the camera.
    pub id: u64,
    /// Object in the zone's frame.
    pub pose: Raw,
}

impl Sample {
    /// Empty storage before a frame is sealed.
    pub const EMPTY: Self = Self { id: 0, pose: [0.0; 16] };

    /// Compare the complete input, including signed zero, before reusing output.
    pub fn unchanged(self, previous: Self) -> bool {
        self.id == previous.id && equal(self.pose, previous.pose)
    }
}

/// A changed camera invalidates every relative pose, even for an unchanged object.
pub(super) fn equal(a: Raw, b: Raw) -> bool {
    a.map(f32::to_bits) == b.map(f32::to_bits)
}

/// Camera-relative affine transform and the matching marker ray. No screen projection is
/// possible until a finished lens and viewport are available.
#[derive(Clone, Copy, Default)]
pub(super) struct Prepared {
    /// Zone to eye for the camera, local to eye for a scene member.
    pub axes: [f64; 9],
    /// Origin in the same frame.
    pub position: [f64; 3],
    /// Unit direction for a HUD marker, zero at the eye.
    pub direction: [f64; 3],
    /// Distance to the eye.
    pub range: f64,
}

/// Apply the three rows in the same order as the gate's display math.
fn rotate(v: [f64; 3], m: &[f64; 9]) -> [f64; 3] {
    core::array::from_fn(|i| v[0] * m[i] + v[1] * m[3 + i] + v[2] * m[6 + i])
}

/// One row of the cached rigid transform, excluding its unused fourth lane.
fn row(raw: &Raw, index: usize) -> [f64; 3] {
    core::array::from_fn(|i| f64::from(raw[4 * index + i]))
}

/// Finish the transform and the HUD ray together. Reject the whole frame on a non-finite input.
fn finish(axes: [f64; 9], position: [f64; 3]) -> Option<Prepared> {
    let [x, y, z] = position;
    let range = math::sqrt(x * x + y * y + z * z);
    if !range.is_finite() || !axes.iter().all(|v| v.is_finite()) {
        return None;
    }
    let direction = if range > 0.0 { position.map(|v| v / range) } else { [0.0; 3] };
    Some(Prepared { axes, position, direction, range })
}

/// Invert the camera once per stripe. A rounded basis need not be exactly orthogonal.
pub(super) fn camera(raw: &Raw) -> Option<Prepared> {
    let [a, b, c] = row(raw, 1);
    let [d, e, f] = row(raw, 2);
    let [g, h, i] = row(raw, 3);
    let adj = [
        e * i - f * h,
        c * h - b * i,
        b * f - c * e,
        f * g - d * i,
        a * i - c * g,
        c * d - a * f,
        d * h - e * g,
        b * g - a * h,
        a * e - b * d,
    ];
    let det = a * adj[0] + b * adj[3] + c * adj[6];
    if !det.is_finite() || det.abs() <= 1e-12 {
        return None;
    }
    let axes = adj.map(|v| v / det);
    finish(axes, rotate(row(raw, 0), &axes).map(|v| -v))
}

/// Compose a same-parent object's pose with the frozen view.
pub(super) fn project(raw: &Raw, view: &Prepared) -> Option<Prepared> {
    let mut axes = [0.0; 9];
    for (i, axis) in axes.chunks_exact_mut(3).enumerate() {
        axis.copy_from_slice(&rotate(row(raw, i + 1), &view.axes));
    }
    let delta = rotate(row(raw, 0), &view.axes);
    finish(axes, core::array::from_fn(|i| delta[i] + view.position[i]))
}
