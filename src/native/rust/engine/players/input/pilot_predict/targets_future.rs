//! The targets of the next steps of one slot (records.h): from the script, or from the records already on the
//! wire; a missing record holds the previous target.
use super::c_api;
use super::model_fit::targets;
use super::pending_parse;
use super::types::{AXES, HORIZON_MAX, MODE_ASSIST, PENDING_TEXT, Record, SOURCE_SCRIPT};

/// predict_future: the targets of steps tick+1..tick+h of slot `slot` (1..N) into raw[0..h]; the steps without a
/// record (they hold the previous one, the first the applied record or the first record read).
pub fn future(
    slot: u32,
    tick: u64,
    limits: &[f32; 8],
    applied: Option<&Record>,
    raw: &mut [[f64; AXES]],
) -> u32 {
    let h = raw.len();
    let mut records = [Record::default(); HORIZON_MAX];
    let mut present = [0u8; HORIZON_MAX];
    if c_api::pilot_source() == SOURCE_SCRIPT {
        let (start, stop) = (c_api::pilot_start(), c_api::pilot_stop());
        for (k, record) in records[..h].iter_mut().enumerate() {
            let t = tick + 1 + k as u64;
            if t >= start && t <= stop {
                c_api::script(slot, t, start, record);
            } else {
                *record = Record { mode: MODE_ASSIST, ..Record::default() };
            }
            present[k] = 1;
        }
    } else {
        let mut text = [0u8; PENDING_TEXT];
        let parsed = c_api::pending(&mut text)
            && pending_parse::parse(
                Some(text.split(|&b| b == 0).next().unwrap_or(&[])),
                tick + 1,
                &mut records[..h],
                &mut present[..h],
            );
        if !parsed {
            present = [0; HORIZON_MAX];
        }
    }
    let mut last = applied.copied().unwrap_or(records[0]);
    let mut missing = 0;
    for k in 0..h {
        if present[k] == 0 {
            records[k] = last;
            missing += 1;
        }
        last = records[k];
        raw[k] = targets(&records[k], limits);
    }
    missing
}
