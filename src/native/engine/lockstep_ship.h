/* Scope the RNG around each fixture ship's original native Move, including the
 * original recursive child walk. This neither replaces weapons nor replicates
 * movement/damage. It does not cover event delivery outside this call. */
#define SHIP_ENTRY 0x2b813c8u
#define SHIP_XL_ENTRY 0x2b9af98u
#define SHIP_MOVE 0x7cc810u
typedef void (*ship_fn)(void *);
typedef struct {uint64_t tick,calls,rng_before,rng_after;} ship_sample;
static ship_sample ship_samples[ACTOR_CAPACITY];
static int ship_installed,ship_restored,ship_seeded;
static unsigned ship_owned_slots;
static uint64_t ship_calls,ship_failures;
static void ship_execute(ship_fn original,ship_sample *s,unsigned actor,uint64_t *rng,void *self) {
    uint64_t saved=rng?*rng:0;
    const int restore_rng=ship_seeded && rng;
    ++actor_all_ship_depth; /* nested ships continue this stream (native_gate_actor_rng_all) */
    __try {
        if(restore_rng) *rng=actor_seed(0x534849505f4d4f56ULL,stats.issued,actor,0,s->calls,0);
        s->rng_before=rng?*rng:0;original(self);s->rng_after=rng?*rng:0;
    } __finally {
        DWORD error=GetLastError();
        --actor_all_ship_depth;
        if(restore_rng) *rng=saved;
        if(AbnormalTermination()) InterlockedIncrement64((volatile LONG64*)&ship_failures);
        SetLastError(error);
    }
}
static void ship_move(void *self) {
    registry_observe_object(self,REGISTRY_SHIP);
    ship_fn original=(ship_fn)(image+SHIP_MOVE);ship_sample *s=NULL;unsigned actor=0;
    const int gated=stats.active && boot_phase==3 && GetCurrentThreadId()==ui_thread;
    if(gated) for(unsigned i=0;i<ACTOR_CAPACITY;i++) {
        if(actor_components[i]==self && *(uint64_t*)((unsigned char*)self+8)==actor_ids[i]) {s=&ship_samples[i];actor=i+1;break;}
    }
    if(!s) {
        world_trace_event *event=world_trace_begin(WT_SHIP,self,NULL,0,0,0,0);
        if(gated && actor_all_on()) actor_all_ship_execute(original,self,actor_all_tls_rng());else original(self);
        world_trace_end(event);return;
    }
    if(s->tick!=stats.issued) {s->tick=stats.issued;s->calls=0;}
    ++s->calls;++ship_calls;
    void **tls=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    uint64_t *rng=tls && tls[0]?(uint64_t*)((unsigned char*)tls[0]+0x318):NULL;
    if(!rng) ++ship_failures;
    ship_execute(original,s,actor,rng,self);
}
static int ship_swap_at(unsigned entry,void *expected,void *value) {
    DWORD old,ignored;if(!VirtualProtect(image+entry,8,PAGE_READWRITE,&old)) return 0;
    void *actual=InterlockedCompareExchangePointer((void*volatile*)(image+entry),value,expected);
    VirtualProtect(image+entry,8,old,&ignored);return actual==expected;
}
static int ship_swap(void *expected,void *value) {return ship_swap_at(SHIP_ENTRY,expected,value);}
static void ship_ml_restore(void);
static void ship_restore(void) {
    ship_ml_restore();
    if(!ship_installed) return;
    if((ship_owned_slots&1) && ship_swap((void*)ship_move,image+SHIP_MOVE)) ship_owned_slots&=~1u;
    if((ship_owned_slots&2) && ship_swap_at(SHIP_XL_ENTRY,(void*)ship_move,image+SHIP_MOVE)) ship_owned_slots&=~2u;
    ship_restored=ship_owned_slots==0;ship_installed=!ship_restored;
}
static int ship_install_slots(void) {
    if(ship_owned_slots || !ship_swap(image+SHIP_MOVE,(void*)ship_move)) return 0;
    ship_owned_slots=1;ship_installed=1;ship_restored=0;
    if(!ship_swap_at(SHIP_XL_ENTRY,image+SHIP_MOVE,(void*)ship_move)) {ship_restore();return 0;}
    ship_owned_slots|=2;return 1;
}
static int ship_install(int seed) {
    if(!boot_mode || GetModuleHandleW(L"x4lan_fixedtick_64.dll") ||
       !hash_ok(image+SHIP_MOVE,1503,"a0346a6203409b640354b5bef3df9521b06d53da40fd23a1c701e562a863ec8b") ||
       !ship_install_slots()) return 0;
    ship_seeded=seed;return 1;
}
/* Medium and large ships' Move in the all-ship RNG scope too (native_gate_actor_rng_ml, a session default; needs
 * native_gate_actor_rng_all; Windows gate). Report: docs/PLAYTEST.md "Big battles: medium and large ships keyed".
 * The ship module above swaps the Move entry of U::ShipSmall (0x2b813c8) and U::ShipExtraLarge (0x2b9af98), the two classes
 * of the battle fixture, and so the all-ship scope (lockstep_actor_all.h) opened for those alone. U::ShipMedium (vtable
 * 0x2b82440, slot 674 at 0x2b83950) and U::ShipLarge (0x2b9bff8, slot at 0x2b9d508) hold the same Move 0x7cc810 and kept the
 * frame's word: their own draws and those of their child walk (weapons, turrets, navigation upkeep) took whatever the frame
 * word was at their turn, and a draw one client made alone earlier in the frame (the probe's frame word parts on many ticks,
 * a few steps, and comes together at the next seed) moved them along. Seen 27 Nov, the showcase's observe battle: the Katana
 * 8008071765d75af6 (ter_m_corvette, a ShipMedium) never opened a ship scope (the draw watch's scopes=0); its turret
 * 800807ecdbbd3fae rescheduled its weapon-mode update at 2,312 (0x4ef380: +0x360 = now + 1 + FloatState(word, 0.5)) with
 * 0.45 on client 1 and 0.03 on client 2, the frame word apart at 2,311 and 2,312, and from that its next pick and the shot on
 * client 1 alone at 2,372 (the split at 2,373 of bs8/bs9/bs10).
 * Here: the two entries point at ship_ml_move (data only, CAS of the vtable slots, before the first tick): a fixture actor's
 * Move runs as X4's, as before; every other one in an admitted frame on the simulation thread runs in
 * actor_all_ship_execute, keyed by (tick, portable ID, the ship's Move ordinal), a ship moved inside another ship's walk
 * continuing that stream. Status ACTOR_RNG_ML calls/keyed/fixture/native; the gate's site check covers both entries.
 * Not here: U::Ship's own entry (an abstract base) and U::ShipExtraSmall (its own Move 0x7e52f0); the Linux gate's all-ship
 * scope (gate_actor_all.h) covers its own classes (a twin needs the Linux ShipMedium and ShipLarge Move entries). */
#define SHIP_M_ENTRY 0x2b83950u
#define SHIP_L_ENTRY 0x2b9d508u
static const unsigned ship_ml_entries[2]={SHIP_M_ENTRY,SHIP_L_ENTRY};
static int ship_ml_installed;
static unsigned ship_ml_slots;
static volatile LONG64 ship_ml_calls,ship_ml_keyed,ship_ml_fixture,ship_ml_native;
static ship_fn ship_ml_original_test;   /* tests: X4's Move */
static void (*ship_ml_scope_test)(ship_fn,void *);
static int ship_ml_fixture_of(void *self) {
    for(unsigned i=0;i<ACTOR_CAPACITY;i++)
        if(actor_components[i]==self && *(uint64_t*)((unsigned char*)self+8)==actor_ids[i]) return 1;
    return 0;
}
static void ship_ml_move(void *self) {
    ship_fn original=ship_ml_original_test?ship_ml_original_test:(ship_fn)(image+SHIP_MOVE);
    InterlockedIncrement64(&ship_ml_calls);
    const int gated=ship_ml_installed && stats.active && boot_phase==3 && GetCurrentThreadId()==ui_thread;
    if(gated && ship_ml_fixture_of(self)) {InterlockedIncrement64(&ship_ml_fixture);original(self);return;}   /* a fixture actor: as before */
    if(gated && actor_all_on()) {
        InterlockedIncrement64(&ship_ml_keyed);
        if(ship_ml_scope_test) ship_ml_scope_test(original,self);
        else {world_trace_event *event=world_trace_begin(WT_SHIP,self,NULL,0,0,0,0);actor_all_ship_execute(original,self,actor_all_tls_rng());world_trace_end(event);}
        return;
    }
    InterlockedIncrement64(&ship_ml_native);original(self);
}
static void ship_ml_restore(void) {
    for(unsigned i=0;i<2;i++) if((ship_ml_slots&(1u<<i)) && ship_swap_at(ship_ml_entries[i],(void*)ship_ml_move,image+SHIP_MOVE)) ship_ml_slots&=~(1u<<i);
    if(!ship_ml_slots) ship_ml_installed=0;
}
/* Both entries still ours (the gate's site check). */
static int ship_ml_owned(void) {
    for(unsigned i=0;i<2;i++) if((ship_ml_slots&(1u<<i)) && *(void**)(image+ship_ml_entries[i])!=(void*)ship_ml_move) return 0;
    return 1;
}
/* gate.actor_rng_ml(): after gate.actor_rng_all(), before the first tick, on the UI thread; 1 armed. Each entry must hold X4's
 * Move (pinned by the ship module's hash of it). */
static int ship_ml_arm(void) {
    if(ship_ml_installed) return stats.active && actor_all_on();
    if(!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId()!=ui_thread || !actor_all_on() || !ship_installed) return 0;
    for(unsigned i=0;i<2;i++) if(*(void**)(image+ship_ml_entries[i])!=(void*)(image+SHIP_MOVE)) return 0;
    ship_ml_calls=ship_ml_keyed=ship_ml_fixture=ship_ml_native=0;
    for(unsigned i=0;i<2;i++) {
        if(!ship_swap_at(ship_ml_entries[i],image+SHIP_MOVE,(void*)ship_ml_move)) {ship_ml_restore();return 0;}
        ship_ml_slots|=1u<<i;
    }
    ship_ml_installed=1;return 1;
}
static int ship_ml_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"installed=%d slots=%u calls=%lld keyed=%lld fixture=%lld native=%lld owned=%d",ship_ml_installed,ship_ml_slots,
                         (long long)ship_ml_calls,(long long)ship_ml_keyed,(long long)ship_ml_fixture,(long long)ship_ml_native,ship_ml_owned());
    return n>0 && (size_t)n<capacity?n:0;
}
