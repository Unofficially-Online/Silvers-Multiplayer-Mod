//! The fill: a site's new block set to the mode's byte before X4 writes in it, at the allocation (the
//! allocation stub's half) or at the in-place solvers' constructor call (the constructor stub's half),
//! counted, and the first blocks queued for 'measure' (C: sinit_fill, sinit_alloc_post, sinit_pre).
use x4::Ordering::SeqCst;
use x4::c::slice_mut;
use x4::data::motion_solver::proposed::function::CONSTRUCT;
use x4::image::{address, rva900};
use x4::{Address, gate};

use super::c_api::site;
use super::call_check::{find, image};
use super::state::STATE;
use super::types::{CATS, MEASURE, MEASURE_PER_SITE, MEASURE_ROWS, Pending, SITES, VERIFY};

/// Site `i`'s block filled with the mode's byte (the family mask and the index range pick the measure/cross
/// byte, the others zeros), counted, and the first blocks queued for 'measure' (C's sinit_fill).
fn fill(i: usize, block: Address) {
    let s = site(i);
    let a = &STATE.arming;
    let index = i as u32;
    let mine = (a.cat_mask.get() >> (u32::from(s.cat) & 31)) & 1 != 0
        && index >= a.only_lo.get()
        && index < a.only_hi.get();
    slice_mut(block.as_c(), s.size as usize).fill(if mine { a.fill_byte.get() } else { 0 });
    let c = &STATE.counts;
    c.fills[if usize::from(s.cat) < CATS { usize::from(s.cat) } else { 0 }].fetch_add(1, SeqCst);
    c.bytes.fetch_add(i64::from(s.size), SeqCst);
    c.count.fetch_add(1, SeqCst);
    let m = &STATE.measure;
    if mine && a.mode.get() == MEASURE && m.site_seen[i].fetch_add(1, SeqCst) < MEASURE_PER_SITE {
        let k = m.pending_n.fetch_add(1, SeqCst);
        if k >= 0 && (k as usize) < MEASURE_ROWS {
            let entry = Pending { block, tick: gate::tick(), site: index, size: s.size };
            m.pending.set_at(k as usize, entry);
        }
    }
}

/// The allocation stub's half: the block of site `site_index`'s allocation, before X4 has it, filled when the
/// requested size is the site's pinned size; returned as it came (C's sinit_alloc_post).
pub fn alloc_post(block: Address, site_index: u32, size: usize) -> Address {
    if block.is_null() || site_index as usize >= SITES {
        return block;
    }
    let i = site_index as usize;
    let c = &STATE.counts;
    if size != site(i).size as usize {
        // not the pinned size: left as X4's allocator gave it
        if c.site_other[i].fetch_add(1, SeqCst) == 0 {
            c.site_first_other[i].store(gate::tick() as i64 + 1, SeqCst);
        }
        c.other.fetch_add(1, SeqCst);
        return block;
    }
    c.site_allocs[i].fetch_add(1, SeqCst);
    c.allocs.fetch_add(1, SeqCst);
    if STATE.arming.mode.get() != VERIFY {
        fill(i, block);
    }
    block
}

/// Where a constructor is: the tests' stand-in, else the image (C's `sinit_test_ctor ? .. : X4P(ctor)`).
fn ctor_at(ctor: u32) -> Address {
    match STATE.arming.test_ctor.get() {
        Some(test) => Address::new(test(ctor) as usize),
        None => address(ctor),
    }
}

/// The constructor stub's half (the in-place solvers): the solver filled, the constructor to jump to; a
/// return address of no in-place site goes on to the solver's constructor unfilled (C's sinit_pre).
pub fn pre(block: Address, ret: usize) -> Address {
    let img = image().value();
    // the call site's 9.00 RVA
    let found = if ret > img + 5 { find(rva900(ret - 5 - img) as u32) } else { None };
    let Some(i) = found.filter(|&i| site(i).alloc == 0) else {
        STATE.counts.unknown.fetch_add(1, SeqCst);
        return ctor_at(CONSTRUCT.rva);
    };
    if !block.is_null() {
        STATE.counts.inplace.fetch_add(1, SeqCst);
        STATE.counts.site_allocs[i].fetch_add(1, SeqCst);
        if STATE.arming.mode.get() != VERIFY {
            fill(i, block);
        }
    }
    ctor_at(site(i).ctor)
}
