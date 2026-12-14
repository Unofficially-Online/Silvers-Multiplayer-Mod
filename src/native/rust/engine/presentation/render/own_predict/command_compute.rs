//! The command model: what the flight control's channels will be, from the previous ones and the held controls,
//! fitted on each authoritative tick (the C's float operations and order).
use super::squares_compute::{dot, gain, init};
use super::types::{BETTER, CHANNELS, CMD_DIM, CommandModel, FEATURES, RANGE_MARGIN, READY, SLOW};

/// The model zeroed, P at its start, every channel's prior "hold" (opred_command_reset).
pub fn reset(m: &mut CommandModel) {
    m.w = [[0.0; CMD_DIM]; CHANNELS];
    m.err_model = [0.0; CHANNELS];
    m.err_hold = [0.0; CHANNELS];
    m.lo = [0.0; CHANNELS];
    m.hi = [0.0; CHANNELS];
    m.samples = 0;
    m.seen = 0;
    m.pad = 0;
    init(&mut m.p, CMD_DIM);
    for c in 0..CHANNELS {
        m.w[c][c] = 1.0;
    }
}

/// The model's input: the previous channels, the features, a constant 1 (opred_command_input).
fn input(u_prev: &[f64; CHANNELS], phi: &[f64; FEATURES]) -> [f64; CMD_DIM] {
    let mut x = [0.0f64; CMD_DIM];
    x[..CHANNELS].copy_from_slice(u_prev);
    x[CHANNELS..CHANNELS + FEATURES].copy_from_slice(phi);
    x[CMD_DIM - 1] = 1.0;
    x
}

/// Channel c's model is used: enough samples and its error below BETTER times holding's (opred_command_ready).
pub fn ready(m: &CommandModel, c: usize) -> bool {
    m.samples >= READY && m.err_model[c] < BETTER * m.err_hold[c]
}

/// One authoritative tick: u_prev and phi gave u_now (opred_command_learn). A non-finite channel ends the tick
/// where it is found, the channels before it already scored, as in C.
pub fn learn(m: &mut CommandModel, u_prev: &[f64; CHANNELS], phi: &[f64; FEATURES], u_now: &[f64; CHANNELS]) {
    let x = input(u_prev, phi);
    let mut k = [0.0f64; CMD_DIM];
    let mut e = [0.0f64; CHANNELS];
    for c in 0..CHANNELS {
        if !u_now[c].is_finite() || !u_prev[c].is_finite() {
            return;
        }
        e[c] = u_now[c] - dot(&m.w[c], &x, CMD_DIM);
        let hold = u_now[c] - u_prev[c];
        m.err_model[c] += SLOW * (e[c] * e[c] - m.err_model[c]);
        m.err_hold[c] += SLOW * (hold * hold - m.err_hold[c]);
        if m.seen == 0 || u_now[c] < m.lo[c] {
            m.lo[c] = u_now[c];
        }
        if m.seen == 0 || u_now[c] > m.hi[c] {
            m.hi[c] = u_now[c];
        }
    }
    m.seen = 1;
    if !gain(&mut m.p, CMD_DIM, &x, &mut k) {
        return;
    }
    for (row, error) in m.w.iter_mut().zip(&e) {
        for (w, gain) in row.iter_mut().zip(&k) {
            *w += gain * error;
        }
    }
    m.samples += 1;
}

/// One predicted step: a ready channel from its model, clamped to the range seen with a tenth of it as margin;
/// any other held (opred_command_step).
pub fn step(m: &CommandModel, u_prev: &[f64; CHANNELS], phi: &[f64; FEATURES], u: &mut [f64; CHANNELS]) {
    let x = input(u_prev, phi);
    for c in 0..CHANNELS {
        let mut v = u_prev[c];
        if ready(m, c) {
            let margin = RANGE_MARGIN * (m.hi[c] - m.lo[c]);
            let y = dot(&m.w[c], &x, CMD_DIM);
            if y.is_finite() {
                v = if y < m.lo[c] - margin {
                    m.lo[c] - margin
                } else if y > m.hi[c] + margin {
                    m.hi[c] + margin
                } else {
                    y
                };
            }
        }
        u[c] = v;
    }
}
