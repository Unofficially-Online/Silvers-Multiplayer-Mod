/* Pilot records and UI events applied in the step their inputs arrive in (native_gate_pilot_early; protocol 5 only).
 *
 * A record captured at tick c is in the proposal sealed with c, and every client holds it when step c+lag starts (lag = k+1):
 * the step cannot start without it. But the probe stages it in slot 6 of that step (apply_inputs), and X4's controls were
 * replayed at the step's start (path_release), so it applied one step later: the pilot delay k+2, one step (28.6 ms at 35 a
 * second) that no network needed. With this, the gate stages both sections itself at the top of the pilot pass, right before
 * the replay, on the MoveWorker that replays them, and the plan's pilot delay may be k+1. k, the permits and what a late
 * input does (the step waits) are unchanged.
 *   agreed    the plan's pilot delay comes from the relay in every permit, the same for every client; it is k+1 only when the
 *             relay was started with --adaptive-early and every client said NGEARLY|5|<token>|<slot>|1 beside its tick 0 report.
 *             A client without this refuses such a plan (stop 190), so no two clients apply at different steps.
 *   stays in  (each one ends the session, the pilot pass fails with the name)
 *     early_source   a record or UI section whose capture tick is not the proposal tick the taken inputs were sealed with
 *     early_refused  / early_ui  one the staging refuses: late, another slot's, conflicting, or its apply tick already past
 *     early_ledger   each record carries a 32-bit hash of everything its sender had replayed up to its capture tick (which
 *                    record and UI section, of which slot, at which tick); it must equal this client's own hash of that tick:
 *                    an input applied at another step, or not at all, on any client is found one pilot delay later
 *     and, as before, stock_delay_mismatch / stock_missing: a record replayed at any tick but its capture plus the delay.
 *   checked   the probe decodes the same inputs in slot 6 as ever; a section it would stage differently than the gate did is
 *             refused there (the session stops).
 *   follows   the delay follows the step rate (relay --adaptive-delay, once every client said NGDELAY|5|<token>|<slot>|1): with the
 *             records applied in the step they arrive in, the delay is the schedule's lag, and an entry that changes the lag
 *             changes the delay, at the proposal tick it names, the same on every client. A shorter one: the tick before it is
 *             quiet, its inputs go into the next record (pstk_build is kept). A longer one: the step whose permit carries
 *             no inputs (a gap) has no record, and the slots hold the last one's stick, aim and trigger, no events (pilot_held).
 * The ledger is byte 42's top bit (the event count's) and four bytes after the record, only while this is on, left out of a
 * record it would not fit in (31 events). Without native_gate_pilot_early no byte and no step differs. */
#define PEARLY_ROWS 64u
typedef struct {uint64_t tick;uint32_t hash;} pearly_row;
static pearly_row pearly_rows[PEARLY_ROWS];
static uint64_t pearly_state,pearly_staged,pearly_ui,pearly_checked,pearly_unchecked,pearly_same_step,pearly_helds;
static const char *pearly_why="-";
static int wire_adaptive;static uint64_t adapt_source;extern int adapt_source_set;   /* lockstep_adaptive.h: protocol 5; the proposal tick of the taken inputs */
static int pearly_hex(char c) {return c>='0' && c<='9'?c-'0':c>='a' && c<='f'?c-'a'+10:-1;}
static int pearly_unhex(const char *text,size_t length,unsigned char *out,size_t capacity,unsigned *n) {
    if(length%2 || length/2>capacity) return 0;
    for(size_t i=0;i<length/2;i++) {
        const int hi=pearly_hex(text[2*i]),lo=pearly_hex(text[2*i+1]);
        if(hi<0 || lo<0) return 0;
        out[i]=(unsigned char)(hi<<4|lo);
    }
    *n=(unsigned)(length/2);return 1;
}
/* gate.pilot_early(on): before the start; afterwards the same value only. */
static int pearly_configure(int on) {
    if(used) return pilot_early==(on!=0);
    pilot_early=on!=0;memset(pearly_rows,0,sizeof(pearly_rows));
    pearly_state=pearly_staged=pearly_ui=pearly_checked=pearly_unchecked=pearly_same_step=pearly_helds=0;pearly_why="-";return 1;
}
/* Every pilot slot flies by stock records (the only ones staged here): else a k+1 plan is refused. */
static int pearly_ready(void) {
    const unsigned all=pilot_slot_count?(pilot_slot_count>=32u?~0u:(1u<<pilot_slot_count)-1u):0u;
    return all && pnat_armed && pnat_mode==PNAT_MODE_STOCK && (pstk_slot_mask&all)==all;
}
static int pearly_ledger_at(uint64_t tick,uint32_t *out) {
    const pearly_row *r=&pearly_rows[tick%PEARLY_ROWS];
    if(!pilot_early || !tick || r->tick!=tick) return 0;
    *out=r->hash;return 1;
}
/* The pilot pass, after this tick's replays: what was applied at it joins the ledger. */
static void pearly_note(uint64_t tick) {
    if(!pilot_early) return;
    uint64_t row[2+PILOT_SLOTS];unsigned n=0;
    row[n++]=tick;row[n++]=uirep_frame_tick==tick?uirep_frame_hash:0;
    for(unsigned k=1;k<=PILOT_SLOTS;k++) row[n++]=!(pstk_slot_mask>>(k-1)&1u)?0:k==1?pstk_frame_hash:pstk_slot_frames[k-1].tick==tick?pstk_slot_frames[k-1].hash:0;
    pearly_state=pstk_fnv((const unsigned char*)row,n*(unsigned)sizeof(*row),pearly_state^PSTK_DOMAIN);
    pearly_row *r=&pearly_rows[tick%PEARLY_ROWS];r->tick=tick;r->hash=(uint32_t)(pearly_state^(pearly_state>>32));
}
/* The pilot pass, first: the delay of the record this step applies, or none (the delay follows the step rate). */
static void pearly_delay(uint64_t tick) {
    pilot_held=0;
    if(!pilot_delay_of) return;
    if(adapt_source_set) {if(adapt_source<tick && tick-adapt_source<=PILOT_DELAY_MAX) pilot_delay=(unsigned)(tick-adapt_source);}
    else if(tick>=pstk_first_apply) {pilot_held=1;++pearly_helds;}
}
static int pearly_fail(const char **why,const char *name) {pearly_why=name;*why=name;return 0;}
/* The pilot pass, before this tick's replays: the stock and UI sections of the inputs this step was admitted with. */
static int pearly_stage(uint64_t tick,const char **why) {
    if(!pilot_early || !wire_adaptive || !tick) return 1;
    for(unsigned i=0;i<wire_clients && i<GATE_CLIENTS_MAX;i++) {
        unsigned char b[256];unsigned n=0;const char *hex=blob_inputs[i];const size_t length=strlen(hex);
        if(!length) continue;
        if(!pearly_unhex(hex,length,b,sizeof(b),&n)) return pearly_fail(why,"early_blob");
        if(n<2 || b[0]!=0x4d || b[1]!=1) continue;                       /* the legacy forms carry neither section */
        for(unsigned at=2;at<n;) {
            if(n-at<2) return pearly_fail(why,"early_blob");
            const unsigned kind=b[at],size=b[at+1];at+=2;
            if(!size || size>n-at) return pearly_fail(why,"early_blob");
            const unsigned char *p=b+at;at+=size;
            if(kind!=0x53 && kind!=0x55) continue;
            if(size<4) return pearly_fail(why,"early_blob");
            const uint16_t capture16=kind==0x53?(uint16_t)(p[2]|p[3]<<8):(uint16_t)(p[1]|p[2]<<8);
            if(!adapt_source_set || capture16!=(uint16_t)adapt_source) return pearly_fail(why,"early_source");
            if(kind==0x53) {
                pstk_record r;uint32_t mine=0;
                if(!pstk_decode(p,size,&r) || !pstk_stage(i+1,p,size,tick-1)) return pearly_fail(why,"early_refused");
                if(r.has_ledger && pearly_ledger_at(adapt_source,&mine)) {
                    if(mine!=r.ledger) return pearly_fail(why,"early_ledger");
                    ++pearly_checked;
                } else ++pearly_unchecked;
                ++pearly_staged;
            } else {
                const char *ui="-";
                if(!uirep_stage(i+1,p,size,tick-1,&ui)) return pearly_fail(why,"early_ui");
                ++pearly_ui;
            }
            if(adapt_source+pilot_delay==tick) ++pearly_same_step;
        }
    }
    return 1;
}
static int pearly_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity,"on=%d delay=%u lookahead=%u staged=%llu ui=%llu same_step=%llu checked=%llu unchecked=%llu follows=%d held=%llu why=%s",pilot_early,pilot_delay,
        wire_lookahead,(unsigned long long)pearly_staged,(unsigned long long)pearly_ui,(unsigned long long)pearly_same_step,
        (unsigned long long)pearly_checked,(unsigned long long)pearly_unchecked,pilot_delay_of!=NULL,(unsigned long long)pearly_helds,pearly_why);
    return n>0 && (size_t)n<capacity?n:0;
}
