//! One dynamic Huffman block: its codes from the symbols' counts, the run-length coded code lengths, the symbols.
use super::bits_write::{reserve, write_bits};
use super::c_api::code_length_order;
use super::lengths_compute::{compute_codes, compute_lengths};
use super::symbols_encode::{encode_distance, encode_length};
use super::types::Out;

/// The code lengths of the literal/length and distance codes, run-length coded: (symbol, its extra value); 16 the
/// last length 3..6 times, 17 and 18 zeros.
fn encode_runs(all: &[u8], runs: &mut [u8; 286 + 30], extras: &mut [u8; 286 + 30]) -> usize {
    let total = all.len();
    let mut count = 0;
    let mut i = 0;
    while i < total {
        let value = all[i];
        let mut run = 1;
        while i + run < total && all[i + run] == value {
            run += 1;
        }
        i += run;
        if value == 0 {
            while run >= 11 {
                let r = if run < 138 { run } else { 138 };
                runs[count] = 18;
                extras[count] = (r - 11) as u8;
                count += 1;
                run -= r;
            }
            if run >= 3 {
                runs[count] = 17;
                extras[count] = (run - 3) as u8;
                count += 1;
                run = 0;
            }
            while run != 0 {
                runs[count] = 0;
                extras[count] = 0;
                count += 1;
                run -= 1;
            }
        } else {
            runs[count] = value;
            extras[count] = 0;
            count += 1;
            run -= 1;
            while run >= 3 {
                let r = if run < 6 { run } else { 6 };
                runs[count] = 16;
                extras[count] = (r - 3) as u8;
                count += 1;
                run -= r;
            }
            while run != 0 {
                runs[count] = value;
                extras[count] = 0;
                count += 1;
                run -= 1;
            }
        }
    }
    count
}

/// The block of `literals` (a byte, or a match length where `distances` is not 0) into `out`, the last of the
/// stream when `last`; false when the output cannot grow (C's gzd_block).
pub fn write_block(out: &mut Out, literals: &[u16], distances: &[u16], last: bool) -> bool {
    let mut literal_freq = [0u32; 286];
    let mut distance_freq = [0u32; 30];
    let mut run_freq = [0u32; 19];
    let mut literal_lengths = [0u8; 286];
    let mut distance_lengths = [0u8; 30];
    let mut run_lengths = [0u8; 19];
    let mut all = [0u8; 286 + 30];
    let mut runs = [0u8; 286 + 30];
    let mut extras = [0u8; 286 + 30];
    let mut literal_codes = [0u16; 286];
    let mut distance_codes = [0u16; 30];
    let mut run_codes = [0u16; 19];
    for (&literal, &distance) in literals.iter().zip(distances) {
        if distance == 0 {
            literal_freq[usize::from(literal)] += 1;
            continue;
        }
        literal_freq[encode_length(u32::from(literal)).code as usize] += 1;
        distance_freq[encode_distance(u32::from(distance)).code as usize] += 1;
    }
    literal_freq[256] = 1;
    compute_lengths(&literal_freq, 15, &mut literal_lengths);
    compute_lengths(&distance_freq, 15, &mut distance_lengths);
    let mut hlit = 286;
    let mut hdist = 30;
    let mut hclen = 19;
    while hlit > 257 && literal_lengths[hlit - 1] == 0 {
        hlit -= 1;
    }
    while hdist > 1 && distance_lengths[hdist - 1] == 0 {
        hdist -= 1;
    }
    all[..hlit].copy_from_slice(&literal_lengths[..hlit]);
    all[hlit..hlit + hdist].copy_from_slice(&distance_lengths[..hdist]);
    let run_count = encode_runs(&all[..hlit + hdist], &mut runs, &mut extras);
    for &run in &runs[..run_count] {
        run_freq[usize::from(run)] += 1;
    }
    compute_lengths(&run_freq, 7, &mut run_lengths);
    while hclen > 4 && run_lengths[code_length_order(hclen - 1)] == 0 {
        hclen -= 1;
    }
    compute_codes(&literal_lengths, &mut literal_codes);
    compute_codes(&distance_lengths, &mut distance_codes);
    compute_codes(&run_lengths, &mut run_codes);
    if !reserve(out, literals.len().wrapping_mul(6).wrapping_add(1024)) {
        return false;
    }
    write_bits(out, if last { 1 } else { 0 }, 1);
    write_bits(out, 2, 2);
    write_bits(out, (hlit - 257) as u32, 5);
    write_bits(out, (hdist - 1) as u32, 5);
    write_bits(out, (hclen - 4) as u32, 4);
    for k in 0..hclen {
        write_bits(out, u32::from(run_lengths[code_length_order(k)]), 3);
    }
    for (&run, &extra) in runs[..run_count].iter().zip(&extras[..run_count]) {
        let symbol = usize::from(run);
        write_bits(out, u32::from(run_codes[symbol]), u32::from(run_lengths[symbol]));
        match run {
            16 => write_bits(out, u32::from(extra), 2),
            17 => write_bits(out, u32::from(extra), 3),
            18 => write_bits(out, u32::from(extra), 7),
            _ => {}
        }
    }
    for (&literal, &distance) in literals.iter().zip(distances) {
        if distance == 0 {
            let symbol = usize::from(literal);
            write_bits(out, u32::from(literal_codes[symbol]), u32::from(literal_lengths[symbol]));
            continue;
        }
        let length = encode_length(u32::from(literal));
        let code = length.code as usize;
        write_bits(out, u32::from(literal_codes[code]), u32::from(literal_lengths[code]));
        if length.bits != 0 {
            write_bits(out, length.extra, length.bits);
        }
        let far = encode_distance(u32::from(distance));
        let code = far.code as usize;
        write_bits(out, u32::from(distance_codes[code]), u32::from(distance_lengths[code]));
        if far.bits != 0 {
            write_bits(out, far.extra, far.bits);
        }
    }
    write_bits(out, u32::from(literal_codes[256]), u32::from(literal_lengths[256]));
    true
}
