//! Recursive least squares (P symmetric, row major) and the dot product every model uses, in the C's float order.
use super::types::{CMD_DIM, DEN_MIN, LAMBDA, P_TRACE, P0};

/// P = P0 times the identity of size n (opred_rls_init: memset, then the diagonal).
pub fn init(p: &mut [f64], n: usize) {
    p[..n * n].fill(0.0);
    for i in 0..n {
        p[i * n + i] = P0;
    }
}

/// Gain k = P x / (lambda + x'Px), then P = (P - k x'P) / lambda; no forgetting while the trace is above its
/// bound; false for a degenerate or non-finite update, P and k unchanged (opred_rls_gain). n <= CMD_DIM.
pub fn gain(p: &mut [f64], n: usize, x: &[f64], k: &mut [f64]) -> bool {
    let mut px = [0.0f64; CMD_DIM];
    let mut trace = 0.0f64;
    for i in 0..n {
        trace += p[i * n + i];
    }
    let lambda = if trace > P_TRACE { 1.0 } else { LAMBDA };
    let mut den = lambda;
    for i in 0..n {
        let mut s = 0.0f64;
        for j in 0..n {
            s += p[i * n + j] * x[j];
        }
        px[i] = s;
        den += x[i] * s;
    }
    if !den.is_finite() || den <= DEN_MIN {
        return false;
    }
    for i in 0..n {
        k[i] = px[i] / den;
    }
    for i in 0..n {
        for j in i..n {
            let v = (p[i * n + j] - k[i] * px[j]) / lambda;
            p[i * n + j] = v;
            p[j * n + i] = v;
        }
    }
    true
}

/// The sum of a[i] b[i] over the first n, from 0 in order (opred_dot).
pub fn dot(a: &[f64], b: &[f64], n: usize) -> f64 {
    let mut s = 0.0f64;
    for i in 0..n {
        s += a[i] * b[i];
    }
    s
}
