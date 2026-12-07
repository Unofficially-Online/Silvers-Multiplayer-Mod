/* The dynamic step rate (native_gate_tick_dynamic = {min=, max=}, a session default; relay --tick-dynamic MIN:MAX; stop
 * reason 232). Shared by the gates; only the Windows gate arms it (the dt word write, trate_write_dt).
 *
 * The session's step rate (native_gate_tick_hz, lockstep_tick.h: dt = 1/hz) changes during play. The relay decides from
 * the load the clients measure (NGLOAD below) and announces each change as a rate entry: epoch E (1, 2, ...), the first
 * step N it holds for, the rate H. Every permit carries the newest entry the relay held when it issued that permit,
 * frozen with the permit (a resend is byte for byte the same), as a field after the window (protocol 4: k[/mask]~E.N.H)
 * or after the mask (protocol 5: mm~E.N.H); a permit issued before the first entry has no field (the wire of a fixed rate,
 * byte for byte). The relay announces N at least TRATE_LEAD steps past its newest permit (more than the 16-step window
 * of lookahead and forwarding: a client that runs step N, on copies or not, holds a permit that carries the entry) and
 * one entry at a time (the next one only after every client reported step N). Every client applies the entry at the same
 * step: in gate_step, after step N's pace hold (step N-1 took the old dt), before its FrameTick: the dt word, the rate,
 * the pace origin (rebased to the deadline just held, so the schedule goes on without a jump), then the presentation
 * modules' hook (TRATE_SWITCHED). The checks that read gate_tick_dt() (stop 4's step, gate_sites_owned's dt word, the
 * "one frame ago" deadlines) follow by themselves; the relay checks each step's real time against its own schedule.
 *
 * A permit's entry: an older epoch still in the ring must be the same copy (else stop: entry_copy); the next epoch is
 * adopted when its step lies after every step this client ran (else entry_late) and no entry is pending (in_flight);
 * any other epoch stops (epoch); an invalid rate or one outside min..max stops (entry_invalid); an entry at a gate that
 * did not arm the dynamic rate stops (not_armed). A pending entry whose step this client passed without applying it
 * stops (missed). A hot joiner takes the rate of step T from its package (join_gate_rec.tick_hz) and the first entry it
 * sees in any epoch (trate_fresh): one whose step it passed must hold that rate (join_rate).
 *
 * Load (advisory, never part of the simulation): each step's own work, its period (FrameTick start to FrameTick start)
 * less the pace hold, the permit wait (with the render-only frames of the gap) and the midstep's MoveWorker cost, the
 * formula of rmid_busy_note; a stall (a period over TRATE_STALL_US: a load, a join, a pause) is left out. Twice a
 * second the gate sends NGLOAD|1|<token>|<slot>|<tick>|<mean busy us>|<steps>|<max busy us>|<hz>|<frame us>: frame, what one
 * more drawn frame takes on this client (0: it draws none), so that the relay leaves room for some. It plans from the
 * slowest slot's mean. A lost one only delays a decision.
 *
 * Test load (native_gate_tick_test_load = {ms=, from=, to=, slot='pK'}, test only, default off): ms of busy wait in
 * each step from..to-1 (main thread, before FrameTick), so a run can force a step down and, after it, a step up. */
#ifndef LOCKSTEP_TICK_RATE_H
#define LOCKSTEP_TICK_RATE_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define TRATE_STOP_REASON 232u
#define TRATE_RING 8u                 /* entries kept to check older permits' copies */
#define TRATE_LEAD 20u                /* relay: N at least this far past the newest permit (> GATE_FORWARD_MAX) */
#define TRATE_LOAD_US 500000u         /* a load report twice a second */
#define TRATE_STALL_US 1000000u       /* a step period over this is a stall, not load */
#define TRATE_TEST_MS_MAX 200u
typedef struct {uint64_t epoch,start;unsigned hz;} trate_entry;
static int trate_armed;               /* gate.tick_dynamic(min, max) */
static unsigned trate_min,trate_max;
static trate_entry trate_ring[TRATE_RING];
static uint64_t trate_epoch;          /* the newest entry held (0: none, the configured rate) */
static int trate_pending;             /* the newest entry is not applied yet */
static int trate_fresh;               /* a hot joiner: its first entry may have any epoch */
static uint64_t trate_switches,trate_last_tick,trate_entries_seen,trate_copies;
static unsigned trate_last_from,trate_last_to,trate_hz_lo,trate_hz_hi;
static const char *trate_why="none";
/* The platform's dt write: 1 when the dt word holds 1/hz (the Windows gate; NULL in tests without an image). */
static __attribute__((unused)) int (*trate_write_dt)(unsigned hz);
/* Load: the last FrameTick start, the window's sums, the last report. */
static int64_t trate_load_last,trate_load_since;
static uint64_t trate_load_sum_us,trate_load_n,trate_load_max_us,trate_load_reports,trate_load_stalls;
/* Test load. */
/* The session clock in start-rate steps, in millionths: each step adds start rate / its rate (exact integers, the same on
 * every client), so it is the step count at a fixed rate and real time after any switch. A joiner's counts its own steps. */
static uint64_t trate_units;
static unsigned trate_test_ms;static uint64_t trate_test_from,trate_test_to,trate_test_steps;

/* gate.tick_dynamic(min, max): before the start; afterwards only the same values. Both valid rates, min <= max, and the
 * configured rate (native_gate_tick_hz, set first) within them. */
static __attribute__((unused)) int trate_configure(double lo,double hi,int started) {
    if(!(lo>=1 && lo<=1000 && hi>=1 && hi<=1000 && lo==(double)(unsigned)lo && hi==(double)(unsigned)hi)) return 0;
    const unsigned a=(unsigned)lo,b=(unsigned)hi;
    if(!gate_tick_hz_valid(a) || !gate_tick_hz_valid(b) || a>b || gate_tick_base<a || gate_tick_base>b) return 0;
    if(started) return trate_armed && trate_min==a && trate_max==b;
    trate_armed=1;trate_min=a;trate_max=b;trate_hz_lo=trate_hz_hi=gate_tick_hz;return 1;
}
static __attribute__((unused)) void trate_reset(void) {
    trate_armed=0;trate_min=trate_max=0;memset(trate_ring,0,sizeof(trate_ring));trate_epoch=0;trate_pending=trate_fresh=0;
    trate_switches=trate_last_tick=trate_entries_seen=trate_copies=0;trate_last_from=trate_last_to=trate_hz_lo=trate_hz_hi=0;
    trate_why="none";trate_load_last=trate_load_since=0;trate_load_sum_us=trate_load_n=trate_load_max_us=trate_load_reports=trate_load_stalls=0;
    trate_units=0;trate_test_ms=0;trate_test_from=trate_test_to=trate_test_steps=0;
}
/* Canonical decimal (no leading zero) at s[0..n): digits used, 0 none. */
static __attribute__((unused)) size_t trate_decimal(const char *s,size_t n,uint64_t *out) {
    size_t i=0;uint64_t v=0;
    for(;i<n && s[i]>='0' && s[i]<='9';i++) {
        const unsigned d=(unsigned)(s[i]-'0');
        if((i && s[0]=='0') || v>(UINT64_MAX-d)/10) return 0;
        v=v*10+d;
    }
    if(i) *out=v;
    return i;
}
/* The permit's rate field at s[0..n): 0 when there is none (*e zeroed: epoch 0), its length when it is ~E.N.H, -1 malformed. */
static __attribute__((unused)) int trate_field(const char *s,size_t n,trate_entry *e) {
    memset(e,0,sizeof(*e));
    if(!n || s[0]!='~') return 0;
    uint64_t v[3]={0,0,0};size_t at=1;
    for(unsigned i=0;i<3;i++) {
        if(i) {if(at>=n || s[at]!='.') return -1;++at;}
        const size_t d=trate_decimal(s+at,n-at,&v[i]);
        if(!d) return -1;
        at+=d;
    }
    if(!v[0] || !v[1] || v[2]>1000 || at>64) return -1;
    e->epoch=v[0];e->start=v[1];e->hz=(unsigned)v[2];
    return (int)at;
}
/* A permit's entry against the entries held (receive time; completed = the last step this client ran). 0 = held or
 * adopted, else TRATE_STOP_REASON (trate_why). Epoch 0 (no field) is a permit from before the first entry: nothing to check. */
static __attribute__((unused)) unsigned trate_note(const trate_entry *e,uint64_t completed) {
    if(!e->epoch) return 0;
    if(!trate_armed) {trate_why="not_armed";return TRATE_STOP_REASON;}
    if(!gate_tick_hz_valid(e->hz) || e->hz<trate_min || e->hz>trate_max || !e->start) {trate_why="entry_invalid";return TRATE_STOP_REASON;}
    ++trate_entries_seen;
    if(e->epoch<=trate_epoch && !trate_fresh) {
        if(trate_epoch-e->epoch<TRATE_RING) {
            const trate_entry *held=&trate_ring[e->epoch%TRATE_RING];
            if(held->epoch!=e->epoch) return 0;   /* a joiner never held it (its first entry was a later one) */
            if(held->start!=e->start || held->hz!=e->hz) {trate_why="entry_copy";return TRATE_STOP_REASON;}
            ++trate_copies;
        }
        return 0;
    }
    if(trate_fresh) {
        trate_fresh=0;
        if(e->start<=completed) {   /* in force at the joiner's first step: it must be the rate its package holds */
            if(e->hz!=gate_tick_hz) {trate_why="join_rate";return TRATE_STOP_REASON;}
            trate_ring[e->epoch%TRATE_RING]=*e;trate_epoch=e->epoch;trate_pending=0;return 0;
        }
    } else {
        if(e->epoch!=trate_epoch+1) {trate_why="epoch";return TRATE_STOP_REASON;}
        if(trate_pending) {trate_why="in_flight";return TRATE_STOP_REASON;}
        if(e->start<=completed) {trate_why="entry_late";return TRATE_STOP_REASON;}
    }
    trate_ring[e->epoch%TRATE_RING]=*e;trate_epoch=e->epoch;trate_pending=1;
    return 0;
}
/* The dt of a step: the pending entry's rate from its step on, the last switch's old rate before its step, else the current
 * rate. For the own ship's path ahead (lockstep_own_predict.h, lockstep_own_solver.h): an entry is known at least TRATE_LEAD
 * steps before its step, so the path's length in seconds takes the new step one step at a time and the drawn ship never jumps. */
static __attribute__((unused)) double gate_tick_dt_at(uint64_t tick) {
    if(trate_pending) {
        const trate_entry *e=&trate_ring[trate_epoch%TRATE_RING];
        if(tick>=e->start) return 1.0/(double)e->hz;
    }
    if(trate_switches && tick<trate_last_tick && trate_last_from) return 1.0/(double)trate_last_from;
    return gate_tick_dt();
}
/* The pace schedule from the deadline just held at the old rate: the next deadline is one new step later. Pure. */
static __attribute__((unused)) void gate_pace_rebase(gate_pace_state *p,int64_t freq,unsigned old_hz) {
    if(!p->origin || !old_hz) return;
    p->origin+=(int64_t)p->count*freq/(int64_t)old_hz;p->count=0;
}
#ifndef TRATE_SWITCHED
#define TRATE_SWITCHED(from,to) ((void)(from),(void)(to))
#endif
/* gate_step, before step tick's FrameTick, after its pace hold: the pending entry when tick is its step. 0, or the stop. */
static __attribute__((unused)) unsigned trate_step(uint64_t tick,int64_t freq) {
    if(!trate_pending) return 0;
    const trate_entry *e=&trate_ring[trate_epoch%TRATE_RING];
    if(tick<e->start) return 0;
    if(tick>e->start) {trate_why="missed";return TRATE_STOP_REASON;}
    trate_pending=0;
    if(e->hz==gate_tick_hz) return 0;
    const unsigned from=gate_tick_hz;
    if(trate_write_dt && !trate_write_dt(e->hz)) {trate_why="dt_word";return TRATE_STOP_REASON;}
    gate_pace_rebase(&gate_pace,freq,from);
    gate_tick_hz=e->hz;
    ++trate_switches;trate_last_tick=tick;trate_last_from=from;trate_last_to=e->hz;
    if(e->hz<trate_hz_lo) trate_hz_lo=e->hz;
    if(e->hz>trate_hz_hi) trate_hz_hi=e->hz;
    TRATE_SWITCHED(from,e->hz);
    return 0;
}
/* Every step, after trate_step: the session clock. */
static __attribute__((unused)) void trate_count(void) {if(gate_tick_hz) trate_units+=(uint64_t)gate_tick_base*1000000u/gate_tick_hz;}
/* One step's start (performance counter) with the idle time before it (pace hold, permit wait, midstep MoveWorker). */
static __attribute__((unused)) void trate_load_note(int64_t at,int64_t freq,uint64_t idle_us) {
    if(!trate_armed || freq<=0) return;
    if(trate_load_last && at>trate_load_last) {
        const uint64_t period=(uint64_t)((at-trate_load_last)*1000000/freq);
        if(period>TRATE_STALL_US) ++trate_load_stalls;
        else {
            const uint64_t busy=period>idle_us?period-idle_us:0;
            trate_load_sum_us+=busy;++trate_load_n;if(busy>trate_load_max_us) trate_load_max_us=busy;
        }
    }
    if(!trate_load_since) trate_load_since=at;
    trate_load_last=at;
}
/* The load report when one is due (twice a second, with steps in it): its text into out, else 0. Resets the window. */
static __attribute__((unused)) int trate_load_report(char *out,size_t capacity,int64_t now,int64_t freq,const char *token,unsigned slot,uint64_t tick,uint64_t frame_us) {
    if(!trate_armed || freq<=0 || !trate_load_since || (now-trate_load_since)*1000000/freq<(int64_t)TRATE_LOAD_US || !trate_load_n) return 0;
    int n=snprintf(out,capacity,"NGLOAD|1|%s|%u|%llu|%llu|%llu|%llu|%u|%llu",token,slot,(unsigned long long)tick,
                   (unsigned long long)(trate_load_sum_us/trate_load_n),(unsigned long long)trate_load_n,(unsigned long long)trate_load_max_us,gate_tick_hz,(unsigned long long)frame_us);
    trate_load_since=now;trate_load_sum_us=trate_load_n=trate_load_max_us=0;
    if(n<=0 || (size_t)n>=capacity) return 0;
    ++trate_load_reports;return n;
}
/* gate.tick_test_load(ms, from, to): test only, before the start; afterwards only the same values. */
static __attribute__((unused)) int trate_test_configure(double ms,double from,double to,int started) {
    if(!(ms>=0 && ms<=TRATE_TEST_MS_MAX && from>=1 && to>=from && ms==(double)(unsigned)ms)) return 0;
    if(started) return trate_test_ms==(unsigned)ms && trate_test_from==(uint64_t)from && trate_test_to==(uint64_t)to;   /* the UI reloaded */
    trate_test_ms=(unsigned)ms;trate_test_from=(uint64_t)from;trate_test_to=(uint64_t)to;return 1;
}
static __attribute__((unused)) int trate_test_due(uint64_t tick) {return trate_test_ms && tick>=trate_test_from && tick<trate_test_to;}
static __attribute__((unused)) int trate_status(char *out,size_t capacity) {
    const trate_entry *e=trate_epoch?&trate_ring[trate_epoch%TRATE_RING]:NULL;
    int n=snprintf(out,capacity,"dynamic=%d min=%u max=%u hz=%u epoch=%llu pending=%s%llu:%u switches=%llu last=%llu:%u->%u "
        "lo=%u hi=%u entries=%llu copies=%llu load_reports=%llu stalls=%llu test_steps=%llu why=%s",
        trate_armed,trate_min,trate_max,gate_tick_hz,(unsigned long long)trate_epoch,trate_pending?"":"-",
        (unsigned long long)(trate_pending && e?e->start:0),trate_pending && e?e->hz:0u,(unsigned long long)trate_switches,
        (unsigned long long)trate_last_tick,trate_last_from,trate_last_to,trate_hz_lo,trate_hz_hi,(unsigned long long)trate_entries_seen,
        (unsigned long long)trate_copies,(unsigned long long)trate_load_reports,(unsigned long long)trate_load_stalls,
        (unsigned long long)trate_test_steps,trate_why);
    return n>0 && (size_t)n<capacity?n:0;
}
#endif
