//! Float inputs only. Reduce in binary64 and keep rounded results only when well away from a binary32
//! midpoint. Large arguments, tiny values, near roots and ambiguous rounding use the original library.
//! The opt-in X4MP_PM_EXHAUSTIVE native test checks the entire binary32 domain against all three entries.

/// The upper 33 significant bits of pi/2 and the residual. A quadrant number here has at most 19 bits,
/// so the high product is exact. Subtraction from the positive input is exact by Sterbenz's lemma.
const HIGH: f64 = 1.570_796_326_734_125_6;
/// Tail of pi/2 after removing HIGH.
const LOW: f64 = 6.077_100_506_506_192e-11;
/// Binary64 spacing at this value is one. The low two bits yield the quadrant after rounding.
const SHIFT: f64 = 6_755_399_441_055_744.0;

/// Taylor through degree 13 on |r| <= 0.786. The first omitted term is smaller than 2.2e-14.
/// Split even and odd powers of z so the two chains can execute independently.
#[inline]
fn sin(r: f64, z: f64, w: f64) -> f64 {
    let a = -1.0 / 6.0 + w * (-1.0 / 5040.0 - w * (1.0 / 39_916_800.0));
    let b = 1.0 / 120.0 + w * (1.0 / 362_880.0 + w * (1.0 / 6_227_020_800.0));
    r + (r * z) * (a + z * b)
}

/// Taylor through degree 14 on the same interval, with a first omitted term smaller than 1.1e-15.
#[inline]
fn cos(z: f64, w: f64) -> f64 {
    let a = -0.5 + w * (-1.0 / 720.0 + w * (-1.0 / 3_628_800.0 - w * (1.0 / 87_178_291_200.0)));
    let b = 1.0 / 24.0 + w * (1.0 / 40_320.0 + w * (1.0 / 479_001_600.0));
    1.0 + z * (a + z * b)
}

/// All admitted magnitudes round to normal f32. Bit 28 is halfway across the 29 discarded bits.
/// Guard 65536 binary64 ulps on either side, covering reduction, polynomial and library error.
#[inline]
fn rounded(y: f64) -> Option<u32> {
    let tail = y.to_bits() & ((1 << 29) - 1);
    if tail.abs_diff(1 << 28) <= 1 << 16 {
        return None;
    }
    Some((y as f32).to_bits())
}

/// Evaluate the requested scalar or the two lanes together. Caller has checked the rounding controls.
/// Exclude exceptional inputs before a conversion can quiet a NaN or raise a denormal exception.
#[inline]
pub fn compute<const N: usize>(bits: u32, cosine: bool) -> Option<[u32; N]> {
    let magnitude = bits & i32::MAX as u32;
    if !((115 << 23)..(146 << 23)).contains(&magnitude) {
        return None;
    }
    let x = f64::from(f32::from_bits(core::hint::black_box(magnitude)));
    let scaled = SHIFT + x * core::f64::consts::FRAC_2_PI;
    let k = scaled - SHIFT;
    let r = (x - k * HIGH) - k * LOW;
    if r.abs() < 1.0 / 4096.0 {
        return None;
    }
    let z = r * r;
    let w = z * z;
    let q = (scaled.to_bits() as u32 & 3) + u32::from(cosine);
    let sign = bits & (1 << 31);
    let mut result = [0; N];
    for (i, out) in result.iter_mut().enumerate() {
        let quadrant = q + i as u32;
        let y = if quadrant & 1 == 0 { sin(r, z, w) } else { cos(z, w) };
        let flip = (quadrant & 2) << 30;
        *out = rounded(y)? ^ flip ^ if !cosine && i == 0 { sign } else { 0 };
    }
    Some(result)
}
