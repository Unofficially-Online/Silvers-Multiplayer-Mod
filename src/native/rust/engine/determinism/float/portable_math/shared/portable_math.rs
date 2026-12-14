//! Public entries preserve the caller's floating-point environment, NaN payloads and signed zeros.
use super::{exponential, hyperbolic, logarithm, power, roots, trigonometry};
use core::hint::black_box;
use x4::ffi::put;
use x4::float::{self, mxcsr, set_mxcsr};

/// Evaluate inside the default MXCSR controls, retaining flags on entry and fencing both sides.
#[inline]
fn evaluate<T, R>(input: T, operation: impl FnOnce(T) -> R) -> R {
    let saved = mxcsr();
    if saved & 0xffc0 == 0x1f80 {
        return operation(input);
    }
    set_mxcsr(0x1f80 | (saved & 0x3f));
    let result = black_box(operation(black_box(input)));
    set_mxcsr(saved);
    result
}

/// Quiet the first double NaN argument, otherwise supply the x86 indefinite value on invalid results.
fn double(result: f64, first: f64, second: f64) -> f64 {
    if !result.is_nan() {
        return result;
    }
    for argument in [first, second] {
        if argument.is_nan() {
            return f64::from_bits(argument.to_bits() | 0x0008_0000_0000_0000);
        }
    }
    f64::from_bits(0xfff8_0000_0000_0000)
}

/// Preserve the original single-precision payload even when evaluation used doubles.
fn single(result: f32, first: f32, second: f32) -> f32 {
    if !result.is_nan() {
        return result;
    }
    for argument in [first, second] {
        if argument.is_nan() {
            return f32::from_bits(argument.to_bits() | 0x0040_0000);
        }
    }
    f32::from_bits(0xffc0_0000)
}

/// Export the paired unary entries using the same binary64 kernel.
macro_rules! unary {
    ($wide:ident, $narrow:ident, $kernel:path) => {
        x4::c_api_function!([] rs_x4pm $wide(x: f64) -> f64 =
            evaluate(x, |a| double($kernel(a), a, 0.0)));
        x4::c_api_function!([] rs_x4pm $narrow(x: f32) -> f32 =
            evaluate(x, |a| single($kernel(f64::from(a)) as f32, a, 0.0)));
    };
}

/// Export a pair of binary entries with first-argument NaN precedence.
macro_rules! binary {
    ($wide:ident, $narrow:ident, $kernel:path) => {
        x4::c_api_function!([] rs_x4pm $wide(x: f64, y: f64) -> f64 =
            evaluate((x, y), |(a, b)| double($kernel(a, b), a, b)));
        x4::c_api_function!([] rs_x4pm $narrow(x: f32, y: f32) -> f32 =
            evaluate((x, y), |(a, b)| single($kernel(f64::from(a), f64::from(b)) as f32, a, b)));
    };
}

unary!(sin, sinf, trigonometry::sin);
unary!(cos, cosf, trigonometry::cos);
unary!(tan, tanf, trigonometry::tan);
unary!(asin, asinf, trigonometry::asin);
unary!(acos, acosf, trigonometry::acos);
unary!(atan, atanf, float::atan);
binary!(atan2, atan2f, float::atan2);
unary!(exp, expf, exponential::exp);
unary!(exp2, exp2f, exponential::exp2);
unary!(expm1, expm1f, hyperbolic::expm1);
unary!(log, logf, logarithm::log);
unary!(log2, log2f, logarithm::log2);
unary!(log10, log10f, logarithm::log10);
unary!(log1p, log1pf, hyperbolic::log1p);
binary!(fmod, fmodf, roots::fmod);
binary!(hypot, hypotf, roots::hypot);
unary!(cbrt, cbrtf, roots::cbrt);
unary!(sinh, sinhf, hyperbolic::sinh);
unary!(cosh, coshf, hyperbolic::cosh);
unary!(tanh, tanhf, hyperbolic::tanh);

// Fold at the argument width before the general pow path, as the two C compilers do.
x4::c_api_function!([] rs_x4pm pow(x: f64, y: f64) -> f64 = evaluate((x, y), |(a, b)| {
    let value = match b.to_bits() {
        0x4000_0000_0000_0000 => a * a,
        0x3ff0_0000_0000_0000 => a,
        0xbff0_0000_0000_0000 => 1.0 / a,
        _ => power::pow(a, b),
    };
    double(value, a, b)
}));

x4::c_api_function!([] rs_x4pm powf(x: f32, y: f32) -> f32 = evaluate((x, y), |(a, b)| {
    let value = match b.to_bits() {
        0x4000_0000 => a * a,
        0x3f80_0000 => a,
        0xbf80_0000 => 1.0 / a,
        _ => power::pow(f64::from(a), f64::from(b)) as f32,
    };
    single(value, a, b)
}));

x4::c_api_function!([] rs_x4pm sincos(x: f64, sin_out: *mut f64, cos_out: *mut f64) = {
    let (s, c) = evaluate(x, |a| {
        let (s, c) = trigonometry::sincos(a);
        (double(s, a, 0.0), double(c, a, 0.0))
    });
    put(sin_out, s);
    put(cos_out, c);
});

x4::c_api_function!([] rs_x4pm sincosf(x: f32, sin_out: *mut f32, cos_out: *mut f32) = {
    let (s, c) = evaluate(x, |a| {
        let (s, c) = trigonometry::sincos(f64::from(a));
        (single(s as f32, a, 0.0), single(c as f32, a, 0.0))
    });
    put(sin_out, s);
    put(cos_out, c);
});

x4::c_api_function!([] rs_x4pm kat() -> u64 = super::known_answers::digest());
