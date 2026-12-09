//! A saved place as X4's PosRot.

/// x, y, z and the forward axis' x and z as X4's PosRot: the position, then the rows right, up, forward; every
/// other float zero (pstart_posrot). Copies and one negation, no arithmetic.
pub fn posrot(place: &[f32; 5], out: &mut [f32; 16]) {
    let (s, c) = (place[3], place[4]);
    *out = [0.0; 16];
    out[0] = place[0];
    out[1] = place[1];
    out[2] = place[2];
    out[4] = c;
    out[6] = -s;
    out[9] = 1.0;
    out[12] = s;
    out[14] = c;
}
