//! Step 4 of the pass, on any worker: the groups of the schedule claimed one at a time and run, each agent's
//! update in X4's JobThread context with its random word (C: ppar_run_group, ppar_work, ppar_helper,
//! ppar_token_take). A helper job does the key pieces it can, waits for the groups, runs groups, and on
//! path_pass's own pass waits for the tail stage and does tail pieces; it lets its token go last.
use core::ffi::c_void;
use core::mem::offset_of;

use x4::data::{navigation_agent, thread_state};
use x4::guard;
use x4::thread::{switch_to_thread, yield_processor};
use x4::{Address, Ordering, gate, lockstep, os};

use super::c_api;
use super::keyed_turns::by_key;
use super::keys_stage::{keys_work, tail_work};
use super::state::STATE;
use super::tables_make::{fail_at, id, task, task_at, task_next, tls_here, us};
use super::types::{AgentFn, Group, Job, PHASE_KEYS, PHASE_TAIL, TOKENS, TRAVEL_DOMAIN, Task, Token};

/// Spins before a waiting worker gives its time slice away.
const SPINS_BEFORE_SWITCH: u32 = 256;

/// The four words of X4's thread block an update reads, as they were before the pass touched them.
pub struct ThreadContext {
    /// The synced game time.
    time: u64,
    /// The previous game time.
    previous: u64,
    /// The random word.
    rng: u64,
    /// The view selector.
    view: u32,
}

impl ThreadContext {
    /// The block's words now.
    pub fn save(tls: Address) -> Self {
        Self {
            time: tls.offset(thread_state::GAME_TIME).load_plain::<u64>(),
            previous: tls.offset(thread_state::PREVIOUS_TIME).load_plain::<u64>(),
            rng: tls.offset(thread_state::RNG_STATE).load_plain::<u64>(),
            view: tls.offset(thread_state::VIEW_SELECTOR).load_plain::<u32>(),
        }
    }

    /// The inline mode's JobThread context: no synced game time, the published view.
    pub fn clear(tls: Address) {
        tls.offset(thread_state::GAME_TIME).store_plain::<u64>(0);
        tls.offset(thread_state::PREVIOUS_TIME).store_plain::<u64>(0);
        tls.offset(thread_state::VIEW_SELECTOR).store_plain::<u32>(0);
    }

    /// The block's words put back.
    pub fn restore(&self, tls: Address) {
        tls.offset(thread_state::GAME_TIME).store_plain::<u64>(self.time);
        tls.offset(thread_state::PREVIOUS_TIME).store_plain::<u64>(self.previous);
        tls.offset(thread_state::VIEW_SELECTOR).store_plain::<u32>(self.view);
        tls.offset(thread_state::RNG_STATE).store_plain::<u64>(self.rng);
    }
}

/// Token `i` (the last one, TOKENS, is the pathing thread's own).
pub fn token_at(i: usize) -> Address {
    Address::new(STATE.tokens.as_ptr() as usize).offset(i * size_of::<Token>())
}

/// An interlocked read of a token's field (C's InterlockedCompareExchange(x, 0, 0)).
pub fn read(t: Address, field: usize) -> i32 {
    t.offset(field).compare_exchange_i32(0, 0)
}

/// One round of a spin wait: the processor told first, then the time slice given away.
pub fn spin(spins: &mut u32) {
    if *spins < SPINS_BEFORE_SWITCH {
        yield_processor();
    } else {
        switch_to_thread();
    }
    *spins = spins.wrapping_add(1);
}

/// The chain word of batch `b` (C's `&ppar_jobs[b].chain`): only the group holding the batch's unkeyed agents
/// writes it.
fn chain_at(b: u16) -> Address {
    Address::new(STATE.jobs.as_ptr() as usize)
        .offset(usize::from(b) * size_of::<Job>() + offset_of!(Job, chain))
}

/// The agent update the groups call: a test's, the agent module's when it is installed, else X4's.
fn agent_update() -> Option<AgentFn> {
    STATE.tests.agent.get().or_else(|| {
        if c_api::agent_installed() != 0 {
            c_api::agent_update_entry().as_c_fn::<AgentFn>()
        } else {
            Some(navigation_agent::function::UPDATE.as_c_fn::<AgentFn>())
        }
    })
}

/// The tasks of one group updated in turn (keyed: in key order) on the thread whose block is `tls`; how many
/// were handed path_lean's hint.
fn run_tasks(group: Group, tls: Address, update: AgentFn) -> i64 {
    let mut hinted = 0i64;
    ThreadContext::clear(tls);
    let mut i = if STATE.now.get() != 0 && group.count > 1 { by_key(group.first) } else { group.first };
    while i != u32::MAX {
        let k = task(i);
        let chain = chain_at(k.batch);
        let ordinal = STATE.jobs.at(usize::from(k.batch)).ordinal;
        // Keyed: the agent keys the word itself. Unkeyed: its batch's word, held by this group only.
        let carries = k.mapped == 0 || c_api::actor_all_on() == 0;
        let word = if carries {
            chain.load_plain::<u64>()
        } else {
            lockstep::seed(TRAVEL_DOMAIN, gate::tick(), u64::from(ordinal), 0, 0, 0)
        };
        tls.offset(thread_state::RNG_STATE).store_plain::<u64>(word);
        if c_api::lean_mode() != 0 && k.mapped != 0 {
            let klass = Address::new(STATE.tables.klass.get() as usize).offset(i as usize * size_of::<u32>());
            let klass = klass.load_plain::<u32>();
            if klass != u32::MAX {
                c_api::hint_set(Address::new(k.agent), id(i), klass);
                hinted += 1;
            }
        }
        let list = task_at(i).offset(offset_of!(Task, list));
        c_api::dock_enter(i, Address::new(k.agent));
        update(k.agent as *mut c_void, list.as_c().cast(), STATE.dt.get(), STATE.time.get(), k.cheap);
        c_api::dock_leave(i, Address::new(k.agent));
        c_api::hint_clear();
        if carries {
            chain.store_plain::<u64>(tls.offset(thread_state::RNG_STATE).load_plain::<u64>());
        }
        i = task_next(i);
    }
    hinted
}

/// One group run on the thread whose block is `tls`; the block's words and path_lean's hint put back however
/// the updates end (C's `__finally`).
fn run_group(group: Group, tls: Address) {
    let Some(update) = agent_update() else {
        return;
    };
    let saved = ThreadContext::save(tls);
    let hinted = guard::finally(
        || run_tasks(group, tls, update),
        || {
            c_api::hint_clear();
            saved.restore(tls);
        },
    );
    if hinted != 0 {
        // once per group: no shared counter per agent
        STATE.counters.hints.fetch_add(hinted, Ordering::SeqCst);
    }
}

/// Groups of `t`'s pass taken until none is left; the groups this thread ran.
pub fn work(t: Address) -> u32 {
    let tls = tls_here();
    if tls.is_null() {
        fail_at(c"tls");
        return 0;
    }
    let mut ran = 0u32;
    let q0 = os::performance_counter();
    loop {
        let i = t.offset(offset_of!(Token, next)).increment_i32() - 1;
        if i >= read(t, offset_of!(Token, total)) {
            break;
        }
        let schedule = Address::new(STATE.tables.schedule.get() as usize);
        let g = schedule.offset(i as usize * size_of::<u32>()).load_plain::<u32>();
        let groups = Address::new(STATE.tables.groups.get() as usize);
        run_group(groups.offset(g as usize * size_of::<Group>()).load_plain::<Group>(), tls);
        ran += 1;
        t.offset(offset_of!(Token, done)).increment_i32();
    }
    let q1 = os::performance_counter();
    if ran != 0 {
        STATE.counters.job_us_acc.fetch_add(us(q0, q1) as i64, Ordering::SeqCst);
    }
    ran
}

/// A helper job (X4's thunk calls it with its token on a JobThread).
pub fn helper(t: Address) {
    STATE.counters.helper_starts.fetch_add(1, Ordering::SeqCst);
    if read(t, offset_of!(Token, phase)) == PHASE_KEYS {
        keys_work(t);
    }
    let mut spins = 0u32;
    while read(t, offset_of!(Token, phase)) == PHASE_KEYS {
        spin(&mut spins);
    }
    let ran = work(t);
    if read(t, offset_of!(Token, own)) != 0 {
        let mut spins = 0u32;
        while read(t, offset_of!(Token, phase)) != PHASE_TAIL {
            spin(&mut spins);
        }
        tail_work(t);
    }
    if ran != 0 {
        STATE.counters.helper_groups.fetch_add(i64::from(ran), Ordering::SeqCst);
    } else {
        STATE.counters.helper_late.fetch_add(1, Ordering::SeqCst);
    }
    t.offset(offset_of!(Token, refs)).decrement_i32();
}

/// A free token taken (its refs 0 -> 1); when every one is held, the pathing thread's own (counted).
pub fn token_take() -> Address {
    for i in 0..TOKENS {
        let t = token_at(i);
        if t.offset(offset_of!(Token, refs)).compare_exchange_i32(0, 1) == 0 {
            return t;
        }
    }
    STATE.timings.no_token.bump();
    let own = token_at(TOKENS);
    own.offset(offset_of!(Token, refs)).store_plain::<i32>(1);
    own
}
