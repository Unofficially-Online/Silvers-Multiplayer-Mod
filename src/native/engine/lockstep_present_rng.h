/* A client's own effects and combat check draw from a private word, never from the simulation's (native_gate_present_rng, a
 * session default; Windows gate; stop 251). Report: docs/PLAYTEST.md "Big battles: medium and large ships keyed".
 *
 * Seen 27 Nov with native_gate_actor_rng_ml (lockstep_ship.h): in the observe battle player 2's destroyer 00000000000a3153 (a
 * ShipLarge, now in a keyed ship scope) drew 1, 2, 2 and 12 times more on client 2 at 2,309, 2,311, 2,315 and 2,321 (the
 * scope's ACTOR_RNG_ROW; the scope counts and keysets equal), the same in every run, the Mars battle likewise (6 draws from
 * about 2,200). The ship-scope draw watch on the destroyer (run 20261127-102056) names both drawers, inside the destroyer's
 * Move on client 2 only:
 *  - SpawnEffect 0xd73e00 (FloatState and the inlined PCG of its placement, 0xd70fe0, 0xd71340) from a hull hit's effect
 *    (HullDamagedEvent -> Defensible::vfunc150 0x4cea10, the call at 0x4cf07d). Whether an effect is spawned depends on
 *    the client: its own effect manager's budget and timers (manager +0x8a4d8 against the thread's time, +0x6990) and its
 *    camera's cull (lockstep_region_camera.h, 0xd723e8);
 *  - the player's combat check 0x70d280 (AttackedComponentEvent -> Object::vfunc126 0x6d0b80, the call at 0x6d0c4f, on the
 *    universe player, this client's own player, for an attacker it owns: player 2's destroyer on client 2) and its weighted
 *    pick 0x7a1300 (Random::I32 at 0x14ddf70).
 * Both are this client's presentation, and a draw one client makes alone inside a keyed scope moves every later draw of
 * that scope in the tick. Here their entries are hooked (each first instruction or two on a trampoline, a jump at the
 * entry): on the simulation's thread in an admitted frame the call runs with the thread's word TLS+0x318 set to its own word
 * and the caller's word put back afterwards, also when an exception unwinds, so neither consumes a simulation draw. The
 * combat check's word comes from this module's call counter (music, this client's own). An effect's word is its call's,
 * the same on every client that makes the call: (tick, the call's return address, the effect's owner's portable key, the
 * call's ordinal among that site's and owner's calls in the tick), because an effect's draws also decide when its
 * EffectObject is made and takes a runtime ID (a per-client word here parted the digest's runtime ID part at 2,095 of the
 * observe battle, run 20261127-113723). An effect made in one of the client's own scopes (the render pass, a view call, the
 * UI) keeps the word it found. Other threads, boot frames and the render pass's own word
 * (render_rng split) pass through as they are. Status PRESENT_RNG per entry calls/drew/draws, off-thread calls.
 * Pins: the first 0x40 bytes of both functions (no other module patches them), the entries as found; every gate tick
 * checks both jumps (stop 251, why entry_lost); the stop restores by CAS.
 * Not here: the Linux gate (no twin: a mixed session turns this off, tools/build_play_overlay.py). */
#define PRNG_STOP_REASON 251u
#define PRNG_ENTRIES 2u
#define PRNG_PAGE 0x1000u
#define PRNG_DOMAIN 0x58344c5052455345ULL   /* "X4LPRESE" */
typedef uint64_t (*prng_effect_fn)(void *,void *,void *,void *,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t);
typedef void (*prng_combat_fn)(void *);
static const struct {unsigned rva,head;const char *name,*sha;unsigned char bytes[8];} prng_entries[PRNG_ENTRIES]={
    {0xd73e00u,7u,"effect","07d1024abc993fdf578f3bd51d40105535a398f85a8c88abc790cafd0d78fc4c",{0x48,0x8b,0xc4,0x4c,0x89,0x48,0x20}},  /* mov rax,rsp; mov [rax+0x20],r9 */
    {0x70d280u,5u,"combat","11ca55fd0e0c360e29df6fce3dd25ef0b3ea67b412d8aaaad851b73847f46473",{0x48,0x89,0x4c,0x24,0x08}}};       /* mov [rsp+8],rcx */
static int prng_installed;
static unsigned prng_on;   /* bit per entry patched */
/* Bit per entry whose calls swap the word (native_gate_present_rng: true both, 'effect' or 'combat' one, 'hooks' neither: the
 * entries hooked and every call passed through, an A/B of the hooks themselves). */
static unsigned prng_swap=3u;
static unsigned char *prng_page;
static unsigned char prng_patched[PRNG_ENTRIES][5];
static const char *prng_why="-",*prng_check_why="-";
static volatile LONG64 prng_failures,prng_foreign;
static uint64_t prng_calls[PRNG_ENTRIES],prng_drew[PRNG_ENTRIES],prng_draws[PRNG_ENTRIES],prng_counter;
static uint64_t *(*prng_word_test)(void);   /* tests: the thread's word */
static int prng_live(void) {return prng_installed && stats.active && boot_phase==3 && GetCurrentThreadId()==ui_thread;}
/* The combat check's private word (a counter's, mixed; never the simulation's): music, this client's own. */
static uint64_t prng_private(void) {return lockstep_seed(PRNG_DOMAIN,++prng_counter,0,0,0,0);}
/* An effect's word: keyed by the call itself, the same on every client that makes the same call. The effect's draws are not
 * only its looks: an element's delay decides when its EffectObject is made and takes a runtime ID (run 20261127-113723, the
 * first build with a per-client word here: the digest's runtime ID part apart at 2,095). So the word is (tick, the call's
 * return address, the effect's owner (the eighth argument, its portable key when it has one), how many such calls came
 * before in the tick): a call one client makes alone moves only later calls of the same site and owner in that tick, never
 * the ship scope's word or another site's effects. */
#define PRNG_EFFECT_KEYS 1024u
static struct {uint32_t site;uint64_t owner;uint32_t count;} prng_effect_keys[PRNG_EFFECT_KEYS];
static unsigned prng_effect_key_count;
static uint64_t prng_effect_tick=UINT64_MAX,prng_effect_overflow;
static uint64_t prng_effect_owner(uint64_t argument) {
    uint64_t runtime=0;unsigned klass=WORLD_KEY_NONE;
    if(argument<0x10000u || argument>=0x800000000000ull || !read_local((const void*)(uintptr_t)(argument+8),&runtime,8) || !runtime) return 0;
    return world_identity_key(runtime,&klass);
}
static uint32_t prng_effect_ordinal(uint32_t site,uint64_t owner) {
    if(prng_effect_tick!=stats.issued) {prng_effect_tick=stats.issued;prng_effect_key_count=0;}
    for(unsigned i=0;i<prng_effect_key_count;i++)
        if(prng_effect_keys[i].site==site && prng_effect_keys[i].owner==owner) return prng_effect_keys[i].count++;
    if(prng_effect_key_count==PRNG_EFFECT_KEYS) {++prng_effect_overflow;return 0x80000000u|prng_effect_key_count;}
    prng_effect_keys[prng_effect_key_count].site=site;prng_effect_keys[prng_effect_key_count].owner=owner;prng_effect_keys[prng_effect_key_count].count=1;
    ++prng_effect_key_count;return 0;
}
static unsigned (*prng_scope_test)(void);   /* tests: lockstep_view_points.h view_ui_scope */
/* Around one call: the thread's word set to the call's word (seed), the caller's back afterwards. NULL: no swap. An effect made
 * in one of the client's own scopes (its render pass, a view call, its UI) keeps the word it found (the render's own word). */
static uint64_t *prng_enter_with(unsigned which,uint64_t seed,uint64_t *saved) {
    if(!prng_live()) {if(GetCurrentThreadId()!=ui_thread) InterlockedIncrement64(&prng_foreign);return NULL;}
    uint64_t *word=prng_word_test?prng_word_test():actor_all_tls_rng();
    if(!word) return NULL;
    ++prng_calls[which];*saved=*word;*word=seed;return word;
}
static uint64_t *prng_enter(unsigned which,uint64_t *saved,uint64_t *seed) {
    if(!prng_live()) return prng_enter_with(which,0,saved);
    *seed=prng_private();return prng_enter_with(which,*seed,saved);
}
static void prng_leave(unsigned which,uint64_t *word,uint64_t saved,uint64_t seed) {
    const uint64_t exit=*word;*word=saved;
    if(exit!=seed) {
        ++prng_drew[which];
        const uint32_t steps=actor_all_steps(seed,exit);
        if(steps!=UINT32_MAX) prng_draws[which]+=steps;
    }
}
/* Diagnostic rows (a ring). Kind 0 (always): a swapped effect call on the simulation's thread that took runtime IDs: the tick,
 * site, owner, ordinal and the IDs by route (shared: the session's list, the same on every client; local: a client's own UI or
 * view list), with the first shared ID. Two clients' rows show whether an effect one client makes alone takes a shared ID.
 * Kind 1 (diagnostic, the ticks of gate.present_rng_trace(first, last)): every effect call on the simulation's thread in an
 * admitted frame, swapped or not, with its scope (view_ui_scope), the word it found (low 32 bits: the simulation's or the
 * scope's, the same on every client while they agree) and the draws it made. */
#define PRNG_ROWS 8192u
typedef struct {uint64_t tick,owner,first_shared;uint32_t site,ordinal,shared,local,kind,scope,swapped,found,draws;} prng_row_t;
static prng_row_t prng_rows_ring[PRNG_ROWS];
static volatile LONG64 prng_rows;
static uint64_t prng_trace_first=1,prng_trace_last=0;
static void prng_row_add(prng_row_t row) {const LONG64 at=InterlockedIncrement64(&prng_rows)-1;prng_rows_ring[(uint64_t)at%PRNG_ROWS]=row;}
static int prng_traced(void) {return stats.issued>=prng_trace_first && stats.issued<=prng_trace_last;}
static uint64_t prng_ids_shared,prng_ids_local;
static struct {int depth;uint32_t shared,local;uint64_t first;} prng_effect_ids;
static void prng_assign_seen(unsigned route,uint64_t id) {
    if(!prng_effect_ids.depth || GetCurrentThreadId()!=ui_thread) return;
    if(route==RID_ROUTE_SHARED) {if(!prng_effect_ids.shared++) prng_effect_ids.first=id;++prng_ids_shared;}
    else {++prng_effect_ids.local;++prng_ids_local;}
}
static prng_effect_fn prng_effect_original_test;
static prng_combat_fn prng_combat_original_test;
static uint32_t prng_site_of(uintptr_t back) {return back>=(uintptr_t)image && back<(uintptr_t)X4P(0x6fa9000u)?(uint32_t)(X4R(back)):0u;}
static uint64_t prng_effect_with(uintptr_t back,void *a1,void *a2,void *a3,void *a4,uint64_t a5,uint64_t a6,uint64_t a7,uint64_t a8,uint64_t a9,uint64_t a10) {
    const prng_effect_fn original=prng_effect_original_test?prng_effect_original_test:(prng_effect_fn)(void*)(prng_page+0x40);
    const int live=prng_live();
    const unsigned scope=live?(prng_scope_test?prng_scope_test():view_ui_scope()):VIEW_UI_NONE;
    if(!live && GetCurrentThreadId()!=ui_thread) InterlockedIncrement64(&prng_foreign);
    const int traced=live && prng_traced();
    if((prng_swap&1u) && live && scope==VIEW_UI_NONE) {
        uint64_t saved=0;
        const uint32_t site=prng_site_of(back);
        const uint64_t owner=prng_effect_owner(a8);
        const uint32_t ordinal=prng_effect_ordinal(site,owner);
        const uint64_t seed=lockstep_seed(PRNG_DOMAIN,stats.issued,site,owner,ordinal,1);
        uint64_t *word=prng_enter_with(0,seed,&saved);
        if(word) {
            /* the IDs this call takes (an outer call's count goes on after a nested one) */
            const uint32_t outer_shared=prng_effect_ids.shared,outer_local=prng_effect_ids.local;const uint64_t outer_first=prng_effect_ids.first;
            prng_effect_ids.shared=prng_effect_ids.local=0;prng_effect_ids.first=0;++prng_effect_ids.depth;
            volatile uint64_t result=0;
            __try {result=original(a1,a2,a3,a4,a5,a6,a7,a8,a9,a10);}
            __finally {
                DWORD error=GetLastError();const uint64_t exit=*word;prng_leave(0,word,saved,seed);
                if(AbnormalTermination()) InterlockedIncrement64(&prng_failures);
                --prng_effect_ids.depth;
                if(prng_effect_ids.shared || prng_effect_ids.local)
                    prng_row_add((prng_row_t){stats.issued,owner,prng_effect_ids.first,site,ordinal,prng_effect_ids.shared,prng_effect_ids.local,0,scope,1,
                                              (uint32_t)saved,0});
                if(traced) {
                    const uint32_t steps=exit==seed?0u:actor_all_steps(seed,exit);
                    prng_row_add((prng_row_t){stats.issued,owner,prng_effect_ids.first,site,ordinal,prng_effect_ids.shared,prng_effect_ids.local,1,scope,1,
                                              (uint32_t)saved,steps});
                }
                prng_effect_ids.shared+=outer_shared;prng_effect_ids.local+=outer_local;if(outer_shared) prng_effect_ids.first=outer_first;
                SetLastError(error);
            }
            return result;
        }
    }
    if(!live) {
        /* outside admitted frames (the load): the effect's view objects take this client's own IDs (lockstep_runtime_ids.h
         * rid_load_effect_depth) */
        volatile uint64_t result=0;++rid_load_effect_depth;
        __try {result=original(a1,a2,a3,a4,a5,a6,a7,a8,a9,a10);}
        __finally {--rid_load_effect_depth;}
        return result;
    }
    if(!traced) return original(a1,a2,a3,a4,a5,a6,a7,a8,a9,a10);
    /* a traced call that keeps the word it found: what it found and what it drew from it */
    uint64_t *word=prng_word_test?prng_word_test():actor_all_tls_rng();
    const uint64_t found=word?*word:0;
    const uint64_t result=original(a1,a2,a3,a4,a5,a6,a7,a8,a9,a10);
    const uint64_t exit=word?*word:0;
    const uint32_t steps=exit==found?0u:actor_all_steps(found,exit);
    prng_row_add((prng_row_t){stats.issued,prng_effect_owner(a8),0,prng_site_of(back),0,0,0,1,scope,0,(uint32_t)found,steps});
    return result;
}
static __attribute__((noinline)) uint64_t prng_effect(void *a1,void *a2,void *a3,void *a4,uint64_t a5,uint64_t a6,uint64_t a7,uint64_t a8,uint64_t a9,uint64_t a10) {
    return prng_effect_with((uintptr_t)__builtin_return_address(0),a1,a2,a3,a4,a5,a6,a7,a8,a9,a10);
}
/* The combat check's music step 0x70d0e0 picks the player's next track (0x7a1300 into Player+0x6998) unless the music mode
 * (*(*(image+0x6cf2218))) is 4 or 5; in those two it keeps the last pick and reads it without a check (0x70d18a/0x70d194).
 * X4's own player has a pick from its start; a player 2..N the gate made has none until its first pick, and a check in
 * mode 4 or 5 before that read address 0 (live 1 Dec 2026, mission sweep run 20261201-010123: client 2 at 6,827, player 2
 * fighting in GM_Destroy_Objects:2, access violation at 0x70d194 with rdx 0, chain mrng_player > 0x7130e7 > prng_combat).
 * Such a check is left out (counted: unpicked=): it is music, this client's own, and the next check in another mode picks. */
#define PRNG_MUSIC_STATE 0x6cf2218u   /* the music system's state: 0x70d146/0x70d173 read the pointer, its first dword the mode */
#define PRNG_MUSIC_PICK 0x6998u       /* Player: the combat music's last pick (0x70d17a writes it, 0x70d18a reads it) */
static volatile LONG64 prng_unpicked;
static int (*prng_unpicked_test)(void *);
static int prng_combat_unpicked(void *player) {
    if(prng_unpicked_test) return prng_unpicked_test(player);
    uint64_t state=0,pick=1;int32_t mode=0;
    if(!player || !read_local(X4P(PRNG_MUSIC_STATE),&state,8) || !state || !read_local((const void*)(uintptr_t)state,&mode,4)) return 0;
    if((uint32_t)(mode-4)>1u) return 0;
    return read_local((const unsigned char*)player+PRNG_MUSIC_PICK,&pick,8) && !pick;
}
static void prng_combat(void *player) {
    const prng_combat_fn original=prng_combat_original_test?prng_combat_original_test:(prng_combat_fn)(void*)(prng_page+0x80);
    if(prng_combat_unpicked(player)) {InterlockedIncrement64(&prng_unpicked);return;}
    uint64_t saved=0,seed=0;uint64_t *word=(prng_swap&2u)?prng_enter(1,&saved,&seed):NULL;
    if(!word) {original(player);return;}
    __try {original(player);}
    __finally {DWORD error=GetLastError();prng_leave(1,word,saved,seed);if(AbnormalTermination()) InterlockedIncrement64(&prng_failures);SetLastError(error);}
}
static const void *prng_handler(unsigned i) {return i==0?(const void*)prng_effect:(const void*)prng_combat;}
static int prng_pins(void) {
    for(unsigned i=0;i<PRNG_ENTRIES;i++) {
        if(memcmp(X4P(prng_entries[i].rva),prng_entries[i].bytes,prng_entries[i].head) || !hash_ok(X4P(prng_entries[i].rva),0x40,prng_entries[i].sha)) {
            pin_failed_rva=prng_entries[i].rva;return 0;
        }
        if(((prng_entries[i].rva+4u)&~15u)!=(prng_entries[i].rva&~15u)) {pin_failed_rva=prng_entries[i].rva;return 0;}
    }
    return 1;
}
static unsigned char *prng_alloc_page(void) {
    const uintptr_t at=(uintptr_t)(X4P(prng_entries[0].rva))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),PRNG_PAGE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            int fits=1;
            for(unsigned i=0;i<PRNG_ENTRIES;i++) {
                const intptr_t d=(intptr_t)p-(intptr_t)(X4P(prng_entries[i].rva)+5);
                if(!(d>INT32_MIN+0x10000 && d<INT32_MAX-0x10000)) fits=0;
            }
            if(fits) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
/* mov rax,imm64; jmp rax (12 bytes) */
static void prng_abs_jump(unsigned char *p,const void *target) {p[0]=0x48;p[1]=0xb8;memcpy(p+2,&target,8);p[10]=0xff;p[11]=0xe0;}
/* The page: per entry a stub (+0x20*i: jump to the handler) and a trampoline (+0x40 + 0x40*i: the entry's first bytes, then
 * jmp [rip] back to entry + head). */
static void prng_write_page(void) {
    memset(prng_page,0xcc,0x100);
    for(unsigned i=0;i<PRNG_ENTRIES;i++) {
        prng_abs_jump(prng_page+0x20u*i,prng_handler(i));
        unsigned char *t=prng_page+0x40u+0x40u*i;const void *back=X4P(prng_entries[i].rva)+prng_entries[i].head;
        memcpy(t,prng_entries[i].bytes,prng_entries[i].head);t+=prng_entries[i].head;
        t[0]=0xff;t[1]=0x25;memset(t+2,0,4);memcpy(t+6,&back,8);
    }
}
static void prng_uninstall(void) {
    if(rid_assign_observer==prng_assign_seen) rid_assign_observer=NULL;
    for(unsigned i=0;i<PRNG_ENTRIES;i++)
        if((prng_on&(1u<<i)) && view_cas_bytes(prng_entries[i].rva,prng_patched[i],prng_entries[i].bytes,5)) prng_on&=~(1u<<i);
    if(!prng_on) prng_installed=0;else prng_why="restore";   /* the page stays: a thread inside a trampoline finishes there */
}
/* gate.present_rng(): before the snapshot load and the first admitted frame, on the UI thread; 1 armed. */
static int prng_arm_mode(unsigned swap);
__attribute__((unused)) static int prng_arm(void) {return prng_arm_mode(3u);}   /* both entries (tests) */
static int prng_arm_mode(unsigned swap) {
    if(prng_installed) return stats.active!=0;
    if(!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId()!=ui_thread) {prng_why="late";return 0;}
    if(!prng_pins()) {prng_why="pins";return 0;}
    if(!prng_page) prng_page=prng_alloc_page();
    if(!prng_page) {prng_why="page";return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(prng_page,PRNG_PAGE,PAGE_READWRITE,&old)) {prng_why="page";return 0;}
    prng_write_page();
    if(!VirtualProtect(prng_page,PRNG_PAGE,PAGE_EXECUTE_READ,&ignored)) {prng_why="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),prng_page,PRNG_PAGE);
    memset(prng_calls,0,sizeof(prng_calls));memset(prng_drew,0,sizeof(prng_drew));memset(prng_draws,0,sizeof(prng_draws));
    prng_failures=prng_foreign=prng_unpicked=0;prng_check_why="-";prng_swap=swap&3u;
    prng_installed=1;   /* before the entries: a call that reaches a stub already takes its word */
    rid_assign_observer=prng_assign_seen;prng_rows=0;prng_ids_shared=prng_ids_local=0;memset(&prng_effect_ids,0,sizeof(prng_effect_ids));
    for(unsigned i=0;i<PRNG_ENTRIES;i++) {
        const int32_t rel=(int32_t)((intptr_t)(prng_page+0x20u*i)-(intptr_t)(X4P(prng_entries[i].rva)+5));
        prng_patched[i][0]=0xe9;memcpy(prng_patched[i]+1,&rel,4);
        if(!view_cas_bytes(prng_entries[i].rva,prng_entries[i].bytes,prng_patched[i],5)) {prng_uninstall();prng_installed=0;prng_why="entry";return 0;}
        prng_on|=1u<<i;
    }
    return 1;
}
/* Every gate tick (lockstep_gate.c, stop 251). */
static int prng_check(void) {
    if(!prng_installed) return 1;
    if(InterlockedCompareExchange64(&prng_failures,0,0)) {prng_check_why="exception";return 0;}
    for(unsigned i=0;i<PRNG_ENTRIES;i++) {
        unsigned char now[5];
        if((prng_on&(1u<<i)) && (!read_local(X4P(prng_entries[i].rva),now,5) || memcmp(now,prng_patched[i],5))) {prng_check_why="entry_lost";return 0;}
    }
    return 1;
}
static int prng_row_text(uint64_t index,char *out,size_t cap) {
    const LONG64 count=InterlockedCompareExchange64(&prng_rows,0,0);int n;
    if((LONG64)index>=count) return 0;
    if(count>(LONG64)PRNG_ROWS && index<(uint64_t)(count-(LONG64)PRNG_ROWS)) return (n=snprintf(out,cap,"index=%llu evicted=1",(unsigned long long)index))>0 && (size_t)n<cap?n:0;
    const prng_row_t r=prng_rows_ring[index%PRNG_ROWS];
    n=snprintf(out,cap,"index=%llu tick=%llu site=%x owner=%016llx ordinal=%u shared=%u local=%u first_shared=%llx kind=%u scope=%u swapped=%u found=%08x draws=%u",
               (unsigned long long)index,(unsigned long long)r.tick,r.site,(unsigned long long)r.owner,r.ordinal,r.shared,r.local,(unsigned long long)r.first_shared,
               r.kind,r.scope,r.swapped,r.found,r.draws);
    return n>0 && (size_t)n<cap?n:0;
}
static int prng_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"installed=%d on=%u swap=%u effect=%llu/%llu/%llu combat=%llu/%llu/%llu foreign=%lld failures=%lld why=%s check=%s overflow=%llu ids=%llu/%llu rows=%lld unpicked=%lld",
                         prng_installed,prng_on,prng_swap,(unsigned long long)prng_calls[0],(unsigned long long)prng_drew[0],(unsigned long long)prng_draws[0],
                         (unsigned long long)prng_calls[1],(unsigned long long)prng_drew[1],(unsigned long long)prng_draws[1],
                         (long long)prng_foreign,(long long)prng_failures,prng_why,prng_check_why,(unsigned long long)prng_effect_overflow,
                         (unsigned long long)prng_ids_shared,(unsigned long long)prng_ids_local,(long long)prng_rows,
                         (long long)prng_unpicked);
    return n>0 && (size_t)n<capacity?n:0;
}
