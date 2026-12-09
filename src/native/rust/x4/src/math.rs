//! The C library's math functions, by the very symbols the C unit calls: identical bits by construction.
//!
//! Checked on the gate DLL: acos, asin, atan2, hypot, pow, lrint, lrintf, llround, nearbyint and nextafter come from
//! UCRT; sin, cos, exp, log and the rest are linked statically from the toolchain's runtime. A Rust module calls
//! these, never Rust's own float methods (which are not in `core`, or are another implementation). The end state
//! ports the statically linked ones into this crate with bit-identity tests (as `float::atan2`).
//! `fabs` and `copysign` are exact bit operations, written here.

unsafe extern "C" {
    /// sin(x)
    pub safe fn sin(x: f64) -> f64;
    /// cos(x)
    pub safe fn cos(x: f64) -> f64;
    /// tan(x)
    pub safe fn tan(x: f64) -> f64;
    /// asin(x)
    pub safe fn asin(x: f64) -> f64;
    /// acos(x)
    pub safe fn acos(x: f64) -> f64;
    /// atan(x)
    pub safe fn atan(x: f64) -> f64;
    /// atan2(y, x)
    pub safe fn atan2(y: f64, x: f64) -> f64;
    /// exp(x)
    pub safe fn exp(x: f64) -> f64;
    /// log(x)
    pub safe fn log(x: f64) -> f64;
    /// log10(x)
    pub safe fn log10(x: f64) -> f64;
    /// log2(x)
    pub safe fn log2(x: f64) -> f64;
    /// pow(x, y)
    pub safe fn pow(x: f64, y: f64) -> f64;
    /// sqrt(x) (the library call; equal to the instruction for every input, as C's errno path is)
    pub safe fn sqrt(x: f64) -> f64;
    /// hypot(x, y)
    pub safe fn hypot(x: f64, y: f64) -> f64;
    /// fmod(x, y)
    pub safe fn fmod(x: f64, y: f64) -> f64;
    /// floor(x)
    pub safe fn floor(x: f64) -> f64;
    /// ceil(x)
    pub safe fn ceil(x: f64) -> f64;
    /// trunc(x)
    pub safe fn trunc(x: f64) -> f64;
    /// round(x)
    pub safe fn round(x: f64) -> f64;
    /// nearbyint(x)
    pub safe fn nearbyint(x: f64) -> f64;
    /// nextafter(x, y)
    pub safe fn nextafter(x: f64, y: f64) -> f64;
    /// lrint(x) (a C long: 32 bits on Windows)
    pub safe fn lrint(x: f64) -> i32;
    /// llround(x)
    pub safe fn llround(x: f64) -> i64;
    /// sinf(x)
    pub safe fn sinf(x: f32) -> f32;
    /// cosf(x)
    pub safe fn cosf(x: f32) -> f32;
    /// sqrtf(x)
    pub safe fn sqrtf(x: f32) -> f32;
    /// atan2f(y, x)
    pub safe fn atan2f(y: f32, x: f32) -> f32;
    /// lrintf(x) (a C long: 32 bits on Windows)
    pub safe fn lrintf(x: f32) -> i32;
}

/// fabs(x): the sign bit cleared (exact, as C's).
#[inline(always)]
pub fn fabs(x: f64) -> f64 {
    f64::from_bits(x.to_bits() & !(1u64 << 63))
}

/// fabsf(x)
#[inline(always)]
pub fn fabsf(x: f32) -> f32 {
    f32::from_bits(x.to_bits() & !(1u32 << 31))
}

/// copysign(x, y)
#[inline(always)]
pub fn copysign(x: f64, y: f64) -> f64 {
    f64::from_bits((x.to_bits() & !(1u64 << 63)) | (y.to_bits() & (1u64 << 63)))
}

/// C's isfinite(x).
#[inline(always)]
pub fn isfinite(x: f64) -> bool {
    x.is_finite()
}

/// C's isnan(x).
#[inline(always)]
pub fn isnan(x: f64) -> bool {
    x.is_nan()
}
