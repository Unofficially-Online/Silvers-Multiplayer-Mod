//! The pose copy's two compositions (C's rc_pose_forward and rc_pose_relative), as
//! determinism/navigation/path_transforms composes: a PosRot is the translation, then three rows of four floats.
//! Simulation floats: the poses every hook below hands X4. C's order of operations in f32, no fused multiply-add; the
//! two use different index conventions (forward reads `upper` by columns, relative reads `tb` by rows), as the C.
#![allow(clippy::needless_range_loop)] // C's index loops over the matrix words, kept side by side with the C

/// `lower` (an object in V) through `upper` (V in a frame): the object in that frame; lower's w words kept.
pub fn forward(lower: &[f32; 16], upper: &[f32; 16]) -> [f32; 16] {
    let mut r = [0.0f32; 16];
    for j in 0..3 {
        r[j] = upper[j] + lower[0] * upper[4 + j] + lower[1] * upper[8 + j] + lower[2] * upper[12 + j];
    }
    r[3] = lower[3];
    for i in 0..3 {
        for j in 0..3 {
            r[4 + 4 * i + j] = lower[4 + 4 * i] * upper[4 + j]
                + lower[5 + 4 * i] * upper[8 + j]
                + lower[6 + 4 * i] * upper[12 + j];
        }
        r[7 + 4 * i] = lower[7 + 4 * i];
    }
    r
}

/// `ta` (a in c) relative to `tb` (b in c): a in b (the difference turned by b's rows, a's rows times b's transposed).
pub fn relative(ta: &[f32; 16], tb: &[f32; 16]) -> [f32; 16] {
    let mut r = [0.0f32; 16];
    let d = [ta[0] - tb[0], ta[1] - tb[1], ta[2] - tb[2]];
    for j in 0..3 {
        r[j] = d[0] * tb[4 + 4 * j] + d[1] * tb[5 + 4 * j] + d[2] * tb[6 + 4 * j];
    }
    r[3] = ta[3];
    for i in 0..3 {
        for j in 0..3 {
            r[4 + 4 * i + j] =
                ta[4 + 4 * i] * tb[4 + 4 * j] + ta[5 + 4 * i] * tb[5 + 4 * j] + ta[6 + 4 * i] * tb[6 + 4 * j];
        }
        r[7 + 4 * i] = ta[7 + 4 * i];
    }
    r
}
