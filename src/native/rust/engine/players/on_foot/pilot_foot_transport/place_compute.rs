//! X4's re-expression of a place between transporters (0x445fc0): a transform in the source room, relative to the
//! source transporter, put at the target transporter in the target's room. PosRots: the translation, then three
//! rows; the w lanes stay. FLOAT: every sum is C's, left to right in f32, no fused multiply-add.
use super::types::MATRIX_FLOATS;

/// Row `i` (1..3) of `m`, its three lanes (C's `m[4 * i] .. m[4 * i + 2]`).
fn row(m: &[f32; MATRIX_FLOATS], i: usize) -> [f32; 3] {
    [m[4 * i], m[4 * i + 1], m[4 * i + 2]]
}

/// `v` in the source transporter's frame: its dot with each of `from`'s three rows (C's local[i]).
fn into_local(v: [f32; 3], from: &[f32; MATRIX_FLOATS]) -> [f32; 3] {
    core::array::from_fn(|i| {
        let axis = row(from, i + 1);
        v[0] * axis[0] + v[1] * axis[1] + v[2] * axis[2]
    })
}

/// A local vector out along the target transporter's three rows, lane `j` (C's sum without the translation).
fn out_of_local(local: [f32; 3], to: &[f32; MATRIX_FLOATS], j: usize) -> f32 {
    local[0] * to[4 + j] + local[1] * to[8 + j] + local[2] * to[12 + j]
}

/// The entity's transform `entity` at the source `from`, put at the target `to` (pftr_place; the result is
/// built apart, so `out` may be one of the inputs as with C's memcpy at the end).
pub fn place(
    entity: &[f32; MATRIX_FLOATS],
    from: &[f32; MATRIX_FLOATS],
    to: &[f32; MATRIX_FLOATS],
) -> [f32; 16] {
    let mut r = [0.0f32; MATRIX_FLOATS];
    let d = [entity[0] - from[0], entity[1] - from[1], entity[2] - from[2]];
    let local = into_local(d, from);
    for j in 0..3 {
        r[j] = out_of_local(local, to, j) + to[j];
    }
    r[3] = entity[3];
    for at in 1..4 {
        let local = into_local(row(entity, at), from);
        for j in 0..3 {
            r[4 * at + j] = out_of_local(local, to, j);
        }
        r[4 * at + 3] = entity[4 * at + 3];
    }
    r
}
