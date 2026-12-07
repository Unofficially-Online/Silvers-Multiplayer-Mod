/* Determinism fix, DEFAULT OFF in the bare gate (a lockstep session's default is
 * 'sync'): native_gate_character_play = 'sync' | 'observe'.
 *
 * DF2 wharf patrol (reports/LOCKSTEP-ON-FOOT-20261101.txt, section 15): the
 * frame word after frame 22 comes in three classes per process (A two draws
 * more than C, B one more), and the class decides the patrol's course. With the
 * draw watch on (lockstep_draw_watch.h, frame mode; df2w1..df2w4) all 8 clients
 * were class A, with identical rows: 151 frame-level draws in frame 22. Three of
 * them are a body starting an animation: NPC::Move 0x6bc420 -> BodyClass::Move
 * 0x380dd0 -> 0x37b6b0 -> slot 17 of the character manager (the static object
 * 0x31bf8d0, vtable SCharacterBaseClass 0x2c90ac8; entry 0x2c90b50 = 0x129fc80)
 * -> SCharacterInstance play 0x12a4ab0 -> Random::FloatState on TLS+0x318
 * (0x12a4caf, the start offset). Slot 17 first gets the character instance
 * through slot 15 0xe68970: AssetManager::GetAssetIntern(*0x391bd78, character,
 * 0, 1). During play that call never loads (lockstep_shape_order.h): a file the
 * loader thread has not finished is queued and NULL comes back, and slot 17
 * returns 0: no play, no draw, no animation event (0x37be06). The play asks
 * the same for the motion; a missing motion is queued with a draw of its own
 * (0x12a4d20, FloatState at 0x12a4e76). So the number of frame-level draws of
 * a frame depends on the loader thread's progress against the MoveWorker: the
 * class. BodyClass calls slot 17 at 0x37bcd5, 0x37bf60 (0x37b6b0) and from
 * StartSequenceAuto 0x37e6e0/0x37ec10 (0x37e92b, 0x37ef28); every call goes
 * through the one vtable entry. The watch makes the MoveWorker slower (an
 * exception per store to the word, about 2260 per frame): the loads finished
 * first on every watched client, all class A.
 *
 * 'sync': slot 17's vtable entry points at a wrapper (data only, no thunk). On
 * the MoveWorker in admitted frames an asset that is not resident (the
 * character, then the motion) is loaded through the engine's synchronous load
 * before the original runs (GetAssetIntern's r8b=1 path, bounded, as
 * shape_order 'sync' does: queue 0x14bb1d0 with 0x21 under the lock 0x6b60ec0,
 * wait on the loader's semaphore *0x6b60ee8), so the play happens the same way
 * on every client; and the original runs with TLS+0x318 keyed from (tick,
 * character, motion, the pair's ordinal in the tick), the caller's word put
 * back afterwards (also when an exception unwinds), so its draws never reach
 * the frame word. Other threads, boot frames and loading pass through.
 * 'observe' keeps the wrapper without loads and without the key: rows only
 * (draws= then counts the play's steps on the caller's word).
 * CHARACTER_PLAY status per tick, CHARACTER_PLAY_ROW per wrapped call: the
 * keys, residency before (r resident, a absent, i a key the manager rejects),
 * the loads (l loaded, u ended without the asset), the result, the words.
 * Pins: slot 17, slot 15, the play and its queue, GetAssetIntern, the load
 * queue and the loader's loop; the object's vtable and the entry are checked
 * every tick. Stop reason 188: the entry or the object no longer ours, a pin
 * change, a load that does not end within CPLAY_WAIT_MS, an unreadable asset
 * entry, no thread word, or an exception through a wrapped call. */
#define CPLAY_OBJECT 0x31bf8d0u
#define CPLAY_VTABLE 0x2c90ac8u
#define CPLAY_SLOT (CPLAY_VTABLE+17u*8u) /* 0x2c90b50 */
#define CPLAY_PLAY 0x129fc80u
#define CPLAY_LOOKUP 0xe68970u
#define CPLAY_START 0x12a4ab0u
#define CPLAY_QUEUED 0x12a4d20u
#define CPLAY_DOMAIN 0x58344c4348415231ULL /* "X4LCHAR1" */
#define CPLAY_WAIT_MS 5000u
#define CPLAY_STOP_REASON 188u
#define CPLAY_RING 4096u
#define CPLAY_PAIRS 256u
enum {CPLAY_OFF,CPLAY_OBSERVE,CPLAY_SYNC};
enum {CPLAY_ABSENT=0,CPLAY_RESIDENT=1,CPLAY_INVALID=2};
/* Slot 17: this, character, motion and nine more (bytes, a float and two doubles on the stack), passed on bit for bit. */
typedef uint64_t (*cplay_fn)(void *,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t);
typedef struct {uint64_t a[9];} cplay_args;
typedef struct {uint64_t tick,character,motion,caller,seed,exit;uint32_t ordinal,pair,draws,load_us;uint8_t before[2],loaded[2],result,mode;int8_t level;uint8_t scope;uint32_t from[6];uint64_t npc;} cplay_row;
static const struct {unsigned rva,size;const char *sha;} cplay_pins[]={
    {CPLAY_PLAY,0xe4u,"ef572ffd5f74eb3c328d1c9ab4de373165a58ce7fa59c024250458d91fd6ddc2"},    /* slot 17 */
    {CPLAY_LOOKUP,0x50u,"e014eab00533d7099da2cb730006f9ca889ee83f32726b5a21f322dd72a13197"},  /* slot 15 */
    {CPLAY_START,0x268u,"90a7b94fe5ed0052f7b4a98239b1459aaeb2299a9b6964b0360cdc57e48ba84b"},  /* the play */
    {CPLAY_QUEUED,0x1cbu,"cb4105d004949042030dc096830562f44b7beb4f2117fb68746aa6e2b02fd814"}, /* the play's queue */
    {0x14bab90u,0x246u,"252b92d6ae56a121c5f2ff3c64296a212541a4b8e647bbbd41450e557a4e4e7d"},  /* GetAssetIntern */
    {0x14bb1d0u,0x158u,"3d8ea0dfd151fa903d557af2356a2483deb04dd2d075de83f51c067733d201c4"},  /* the load queue */
    {0x14dc750u,0x1d0u,"c955b702b116e56312397c65147b13ed9420c56507e809875b0ff523a643b479"},  /* XLib::AssetLoadThread's loop */
    {0x6bf470u,0x40u,"97b8675ca90268f91a671d5de918f2d80709ad7c78922fe6812ffa5e78c3b5e1"}};  /* U::NPC slot 619 (the near rule) */
static int cplay_installed,cplay_restored,cplay_mode;
/* native_gate_character_play_noload (measurement only, 2 Dec): 'sync' keys the plays' words but loads nothing (the
 * memory A/B of the sync loads against the keyed words; not deterministic: a test of one client). */
static int cplay_noload;
/* Near rule (native_gate_character_near = N and native_gate_character_near_activation = A, 3 Dec; 0: off; session
 * defaults 9 and 10). The 2 Dec solo flights (memgrow fly) ended about 1 GB of private bytes higher with the
 * synchronous character loads than without them, and the 4-player map hour grew 0.2 GB a game minute a client while
 * the players flew (0.016 parked). Where the loads came from (3 Dec, solo flights on 9.00, private at tick 5400):
 * all 281 of a flight were a station person's ACTIVATION (slot 619, below), at attention 9, none from its Moves; with
 * no synchronous load at all (native_gate_character_play_noload) X4's own loads made all 186 asked characters
 * resident as well, and the flight still ended 1 GB lower (11.99 against 13.04 GB): the cost is a body built WITH its
 * character at activation, for every person of every station a player passes, not the characters themselves.
 * 'Near' is X4's own attention level (+0x1ec, 1..11) of the asking body: the NPC whose activation or Move
 * (lockstep_move_rng.h bclk_self) runs on this thread, its own level or that of the first object of its +0x70 chain
 * that has its own level (+0xd1). Attention comes from every player's view point on every client
 * (lockstep_view_points.h: the shadow universe evaluates each slot's ship; 10 an interior holding a player, 9 a player
 * within the nearby radius, 8 a player's zone, 7 within the zone's size + 50 km, 6 else), so it is the same on every
 * client at every tick. A body below the rule's level (A for an activation, N for a Move or a play): the lookup (slot
 * 15) answers none without asking X4 (no load, no request, its expiry not moved on) and a play (slot 17) is declined
 * without running, on every client alike, whatever this client holds; at the level or above, a player's body, or a
 * play or lookup outside an NPC's activation and a body's Move: as before (sync loads). So a person is built without
 * its character unless a player is in its interior, and gets it in its first Move near a player (9), as X4 does when
 * its loader has not finished the character at the activation. A character no near body asks for is not asked for
 * any more, so X4's own expiry unloads it (character keep: motions only, below). Live (flyNB, A 10, N 9): 11.85 GB
 * at tick 5400 against 13.04 with the rule off, 169 plays as without synchronous loads (the people still animate),
 * the memory falling again once the stations are passed. Status near=N:masked_lookups:masked_plays
 * activate=installed:calls:A, and per asker level (index 0: no body, 1..12: level 0..11) absent= and resident=. */
static int cplay_near,cplay_near_activation;
static uint64_t cplay_near_masked_lookups,cplay_near_masked_plays,cplay_level_absent[13],cplay_level_resident[13],cplay_scope_absent[VIEW_UI_SCOPES];
#define CPLAY_LEVEL_NONE (-1)
#define CPLAY_LEVEL_PLAYER 12
/* The activation path (3 Dec, run flyM3: all 281 synchronous character loads of a solo flight, none in a Move):
 * SetAttention 0x3d5660 stores an object's new level (+0x1ec, 0x3d56eb) and calls its slot 701 (0x3d5740); Positional's
 * slot 701 0x753480 calls slot 619 (+0x1358, 0x753981) of an object that turns active (IsActiveAtAttention: 7 or more,
 * so a zone near a player, not the player); U::NPC's slot 619 0x6bf470 builds the person's body (BodyClass at +0x4e0,
 * 0x383cd0), which asks slot 15 for its character (0x37af70, 0x37b01c). Seventeen other callers of slot 619 run the
 * same body build. While the near rule is armed U::NPC's entry +0x1358 points at cplay_activate: it notes the NPC as
 * this thread's asking body for the call (an activation inside a Move is the innermost), so the lookup and the play
 * judge that NPC's level. Data only (one vtable entry, CAS); off the simulation thread the original runs unnoted. */
#define CPLAY_ACTIVATE 0x6bf470u
#define CPLAY_NPC_VTABLE 0x2b38a48u
#define CPLAY_ACTIVATE_SLOT 0x1358u
typedef uint64_t (*cplay_activate_fn)(void *,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t);
static __thread void *cplay_activating;
static int cplay_activate_installed;
static uint64_t cplay_activations;
static cplay_activate_fn cplay_activate_override;   /* tests only */
static uint64_t cplay_activate(void *self,uint64_t a2,uint64_t a3,uint64_t a4,uint64_t a5,uint64_t a6,uint64_t a7,uint64_t a8) {
    const cplay_activate_fn original=cplay_activate_override?cplay_activate_override:(cplay_activate_fn)(void *)(X4P(CPLAY_ACTIVATE));
    if(GetCurrentThreadId()!=ui_thread) return original(self,a2,a3,a4,a5,a6,a7,a8);
    void *const outer=cplay_activating;cplay_activating=self;++cplay_activations;
    volatile uint64_t result=0;
    __try {result=original(self,a2,a3,a4,a5,a6,a7,a8);}
    __finally {cplay_activating=outer;}
    return result;
}
static void cplay_activate_install(int on) {
    unsigned char *slot=X4P(CPLAY_NPC_VTABLE)+CPLAY_ACTIVATE_SLOT;DWORD old,ignored;
    void *from=on?(void *)(X4P(CPLAY_ACTIVATE)):(void *)cplay_activate,*to=on?(void *)cplay_activate:(void *)(X4P(CPLAY_ACTIVATE));
    if(on==cplay_activate_installed || !VirtualProtect(slot,8,PAGE_READWRITE,&old)) return;
    if(InterlockedCompareExchangePointer((void *volatile *)slot,to,from)==from) cplay_activate_installed=on;
    VirtualProtect(slot,8,old,&ignored);
}
/* The asking body's portable ID for the rows (0: none or no portable ID): the activating NPC, else the moving body. */
static uint64_t cplay_asker_id(void) {
    if(cplay_activating) {
        uint64_t runtime=0;unsigned klass=0;
        return read_local((unsigned char *)cplay_activating+8,&runtime,8) && runtime?world_identity_key(runtime,&klass):0;
    }
    return bclk_inside?bclk_npc:0;
}
/* The asking body's attention level: CPLAY_LEVEL_NONE outside an NPC's activation and outside a body's Move (or
 * unreadable), CPLAY_LEVEL_PLAYER for a player's body in its Move, else 0..11. */
static int cplay_asker_level(void) {
    unsigned char *object=cplay_activating;
    if(!object) {
        if(!bclk_inside || !bclk_self) return CPLAY_LEVEL_NONE;
        if(bclk_site==MRNG_PLAYER) return CPLAY_LEVEL_PLAYER;
        object=bclk_self;
    }
    for(unsigned depth=0;object && depth<8;depth++) {
        unsigned char own=0;int level=0;
        if(!read_local(object+0xd1,&own,1)) return CPLAY_LEVEL_NONE;
        if(own) {
            if(!read_local(object+0x1ec,&level,4) || level<0 || level>11) return CPLAY_LEVEL_NONE;
            return level;
        }
        if(!read_local(object+0x70,&object,8)) return CPLAY_LEVEL_NONE;
    }
    return CPLAY_LEVEL_NONE;
}
/* An NPC's activation is judged by cplay_near_activation (when set), its Moves and plays by cplay_near. */
static int cplay_level_far(int level) {
    const int rule=cplay_activating && cplay_near_activation>0?cplay_near_activation:cplay_near;
    return rule>0 && level>=0 && level<=11 && level<rule;
}
static unsigned cplay_level_index(int level) {return level==CPLAY_LEVEL_PLAYER?12u:level<0?0u:(unsigned)level+1u;}
/* With noload: the distinct characters a lookup found absent, and how many of them X4's own (asynchronous) load made
 * resident later (checked every 30 ticks between steps). Status noload=asked:resident_later. */
#define CPLAY_NOLOAD_KEYS 2048u
static uint64_t cplay_noload_keys[CPLAY_NOLOAD_KEYS];static uint8_t cplay_noload_seen[CPLAY_NOLOAD_KEYS];
static unsigned cplay_noload_count,cplay_noload_resident;static uint64_t cplay_noload_last=UINT64_MAX;
static void cplay_noload_add(uint64_t key) {
    for(unsigned i=0;i<cplay_noload_count;i++) if(cplay_noload_keys[i]==key) return;
    if(cplay_noload_count<CPLAY_NOLOAD_KEYS) cplay_noload_keys[cplay_noload_count++]=key;
}
static volatile LONG64 cplay_failures,cplay_rows,cplay_foreign;
static uint64_t cplay_calls,cplay_frame_calls,cplay_native,cplay_resident,cplay_absent,cplay_invalid,cplay_loads,cplay_unloaded,
    cplay_load_us,cplay_load_max_us,cplay_keyed,cplay_declined,cplay_draws,cplay_uncounted,cplay_overflow,cplay_tick=UINT64_MAX;
static struct {uint64_t character,motion;uint32_t count;} cplay_pairs[CPLAY_PAIRS];
static unsigned cplay_pair_count;
/* The key of a keyed play (17 Nov): the tick, the CALLER's word and how many plays came from that word before in the
 * tick. Until then it was (tick, character, motion, the pair's ordinal), and the character and motion keys are this
 * process's asset handles: the same body's play had character=..82b2 on one client and ..826c on the other (run sw48,
 * tick 1849, the caller's word equal), so the two clients keyed it differently, the play's random start offset
 * differed, and every station person's animation ran out of phase from its first tick (BODY_CLOCK_ROW: remaining
 * 3.07 s against 6.84 s at elapsed 0.03). Their animations then ended at different ticks, and with them the people's
 * scripts (the dock marshal's cues up to 90 ticks apart: runtime IDs taken at different ticks). The caller's word is
 * the same on every client: the frame's word, a script's keyed word, or an NPC's own word of the tick
 * (lockstep_move_rng.h). */
static struct {uint64_t caller;uint32_t count;} cplay_callers[CPLAY_PAIRS];
static unsigned cplay_caller_count;
static uint32_t cplay_caller_ordinal(uint64_t caller) {
    for(unsigned i=0;i<cplay_caller_count;i++) if(cplay_callers[i].caller==caller) return cplay_callers[i].count++;
    if(cplay_caller_count==CPLAY_PAIRS) return 0x80000000u|(uint32_t)cplay_frame_calls;   /* counted with the pairs' overflow */
    cplay_callers[cplay_caller_count].caller=caller;cplay_callers[cplay_caller_count].count=1;
    ++cplay_caller_count;return 0;
}
static cplay_row cplay_ring[CPLAY_RING];
static const char *cplay_stage="idle";
/* Keep-alive (native_gate_character_keep = true, a session default with 'sync': a residency is masked by the sync loads
 * above, so a client that keeps an asset and one that loads it again play at the same tick; 29 Nov laptop, slot 1 keeping
 * and slot 2 not: the rk9 flight without and with the nav mesh 'agreed' release and the battle plan, all in sync with
 * every census equal; no working set or private bytes more than the run-to-run spread, about 0.3 GB). The laptop's rk9 flight (29 Nov,
 * client 2) loaded motion 0000000700000013 six times (52-449 ms; tick 4785: 449 ms, the run's longest step), each time
 * after it had expired from the AssetManager: GetAssetIntern [F, 9.00] sets an entry's expiry (+0x18) at every access from
 * the asset's own keep time (its vfunc +0x48) unless the entry's flag +0x20 & 4 holds it, and an expired entry reads as
 * absent. Here every key this module loaded (a play's character or motion, a lookup's character) is asked for again
 * every CPLAY_KEEP_TICKS while it is resident, on the gate's main thread between steps (the MoveWorker joined), through
 * GetAssetIntern(manager, key, 0, 1) as the engine's own lookups ask: its expiry moves on and it stays loaded. A key that
 * went absent anyway is dropped (its next load keeps it again). At most CPLAY_KEEP keys, the oldest replaced. Keys are
 * this process's asset handles and never leave it. Status keep=on:keys:touches:dropped. */
#define CPLAY_KEEP 128u
#define CPLAY_KEEP_TICKS 30u
#define CPLAY_GET_ASSET 0x14bab90u
typedef uint64_t (*cplay_get_fn)(void *,uint64_t,uint32_t,uint32_t);
static int cplay_keep_on;
static uint64_t cplay_keep_keys[CPLAY_KEEP];
static unsigned cplay_keep_count,cplay_keep_next;
static uint64_t cplay_keep_touches,cplay_keep_dropped,cplay_keep_last=UINT64_MAX;
static cplay_get_fn cplay_keep_get;   /* X4's GetAssetIntern (a test's own) */
/* MoveWorker (a load just made the key resident); the main thread reads the list only while the MoveWorker is joined. */
static void cplay_keep_add(uint64_t key) {
    if(!cplay_keep_on) return;
    for(unsigned i=0;i<cplay_keep_count;i++) if(cplay_keep_keys[i]==key) return;
    if(cplay_keep_count<CPLAY_KEEP) {cplay_keep_keys[cplay_keep_count++]=key;return;}
    cplay_keep_keys[cplay_keep_next]=key;cplay_keep_next=(cplay_keep_next+1u)%CPLAY_KEEP;
}
static int cplay_fail(const char *why) {cplay_stage=why;InterlockedIncrement64(&cplay_failures);return 0;}
/* Admitted frames on the MoveWorker only. */
static int cplay_live(void) {
    return cplay_installed && stats.active && boot_phase==3 && GetCurrentThreadId()==ui_thread && !InterlockedCompareExchange64(&cplay_failures,0,0);
}
/* Key's asset: resident, absent or a key GetAssetIntern rejects (type byte 1..15, index below the type's table size); -1 unreadable. */
static int cplay_residency(const sorder_loader *loader,uint64_t key) {
    unsigned char *entry=loader->manager?sorder_entry(loader,key):NULL;void *asset=NULL;
    if(!entry) return CPLAY_INVALID;
    if(!created_read(entry,&asset,8)) return -1;
    return asset?CPLAY_RESIDENT:CPLAY_ABSENT;
}
/* The engine's synchronous load of key, bounded: 1 resident afterwards, 0 ended without it, -1 failed (stops the gate). */
static int cplay_load(const sorder_loader *loader,uint64_t key,unsigned timeout_ms,uint32_t *spent_us,int keep) {
    if(!loader->queue || !loader->lock || !loader->done) return cplay_fail("loader")-1;
    LARGE_INTEGER start,now,frequency;QueryPerformanceCounter(&start);QueryPerformanceFrequency(&frequency);
    EnterCriticalSection(loader->lock);
    uint64_t at=key;DWORD waited=WAIT_FAILED;
    if(loader->queue(loader->manager,&at,SORDER_SYNC_FLAGS)&0xffu) waited=WaitForSingleObject(loader->done,timeout_ms);
    LeaveCriticalSection(loader->lock);
    QueryPerformanceCounter(&now);uint64_t us=frequency.QuadPart?(uint64_t)((now.QuadPart-start.QuadPart)*1000000/frequency.QuadPart):0;
    *spent_us=us>UINT32_MAX?UINT32_MAX:(uint32_t)us;cplay_load_us+=us;if(us>cplay_load_max_us) cplay_load_max_us=us;
    if(waited!=WAIT_OBJECT_0) return cplay_fail(waited==WAIT_TIMEOUT?"sync_timeout":"sync_queue")-1;
    int after=cplay_residency(loader,key);
    if(after<0) return cplay_fail("asset_entry")-1;
    if(after==CPLAY_RESIDENT) {++cplay_loads;if(keep) cplay_keep_add(key);return 1;}
    ++cplay_unloaded;return 0;
}
/* How many calls with this character and motion came before in this tick (the key's ordinal). */
static uint32_t cplay_pair(uint64_t character,uint64_t motion) {
    for(unsigned i=0;i<cplay_pair_count;i++) if(cplay_pairs[i].character==character && cplay_pairs[i].motion==motion) return cplay_pairs[i].count++;
    if(cplay_pair_count==CPLAY_PAIRS) {++cplay_overflow;return 0x80000000u|(uint32_t)cplay_frame_calls;}
    cplay_pairs[cplay_pair_count].character=character;cplay_pairs[cplay_pair_count].motion=motion;cplay_pairs[cplay_pair_count].count=1;
    ++cplay_pair_count;return 0;
}
#define CPLAY_ORIGINAL original(self,character,motion,x->a[0],x->a[1],x->a[2],x->a[3],x->a[4],x->a[5],x->a[6],x->a[7],x->a[8])
/* Testable core: the original, the loader and the calling thread's word as arguments. */
static uint64_t cplay_execute(cplay_fn original,const sorder_loader *loader,uint64_t *word,void *self,uint64_t character,uint64_t motion,
                              const cplay_args *x,unsigned timeout_ms) {
    if(!cplay_live()) {
        if(GetCurrentThreadId()!=ui_thread) InterlockedIncrement64(&cplay_foreign);else ++cplay_native;
        return CPLAY_ORIGINAL;
    }
    if(!word) {cplay_fail("word");return CPLAY_ORIGINAL;}
    if(cplay_tick!=stats.issued) {cplay_tick=stats.issued;cplay_frame_calls=0;cplay_pair_count=0;cplay_caller_count=0;}
    cplay_row r;memset(&r,0,sizeof(r));
    r.tick=stats.issued;r.character=character;r.motion=motion;r.mode=(uint8_t)cplay_mode;
    const int level=cplay_asker_level();r.level=(int8_t)level;r.npc=cplay_asker_id();
    if(cplay_mode==CPLAY_SYNC && cplay_level_far(level)) {   /* far from every player: declined on every client, nothing run */
        r.ordinal=(uint32_t)cplay_frame_calls;r.result=4;++cplay_calls;++cplay_frame_calls;++cplay_near_masked_plays;++cplay_declined;
        bclk_played(self,character,motion,0,1);
        LONG64 at=InterlockedIncrement64(&cplay_rows)-1;cplay_ring[(uint64_t)at%CPLAY_RING]=r;
        return 0;
    }
    r.ordinal=(uint32_t)cplay_frame_calls;r.pair=cplay_pair(character,motion);++cplay_calls;++cplay_frame_calls;
    const uint64_t keys[2]={character,motion};
    for(unsigned i=0;i<2;i++) {
        int state=cplay_residency(loader,keys[i]);
        if(state<0) {cplay_fail("asset_entry");return CPLAY_ORIGINAL;}
        r.before[i]=(uint8_t)state;
        if(state==CPLAY_RESIDENT) ++cplay_resident;else if(state==CPLAY_ABSENT) ++cplay_absent;else ++cplay_invalid;
        if(state==CPLAY_ABSENT && cplay_mode==CPLAY_SYNC && !cplay_noload) {
            uint32_t us=0;int got=cplay_load(loader,keys[i],timeout_ms,&us,i==1 || !cplay_near);   /* near rule: motions (keys[1]) only */
            r.load_us+=us;
            if(got<0) return CPLAY_ORIGINAL; /* the gate stops at the tick check */
            r.loaded[i]=got?1:2;
        }
    }
    const int keyed=cplay_mode==CPLAY_SYNC;
    r.caller=*word;
    if(keyed) {r.seed=lockstep_seed(CPLAY_DOMAIN,r.tick,r.caller,0,cplay_caller_ordinal(r.caller),0);++cplay_keyed;}
    volatile uint64_t result=0;
    __try {
        if(keyed) *word=r.seed;
        result=CPLAY_ORIGINAL;
    } __finally {
        DWORD error=GetLastError();
        r.exit=*word;
        if(keyed) *word=r.caller;
        if(AbnormalTermination()) cplay_fail("exception");
        SetLastError(error);
    }
    r.result=(uint8_t)(result&0xffu);if(!r.result) ++cplay_declined;
    /* lockstep_move_rng.h: the station people's animation clock; a play outside a body's Move counts when it is the simulation's own */
    bclk_played(self,character,motion,r.result!=0,bclk_inside || view_ui_scope()==VIEW_UI_NONE);
    r.draws=script_rng_steps(keyed?r.seed:r.caller,r.exit);
    if(r.draws==UINT32_MAX) ++cplay_uncounted;else cplay_draws+=r.draws;
    LONG64 at=InterlockedIncrement64(&cplay_rows)-1;cplay_ring[(uint64_t)at%CPLAY_RING]=r;
    return result;
}
#undef CPLAY_ORIGINAL
/* The vtable entry's target. */
static uint64_t cplay_play(void *self,uint64_t character,uint64_t motion,uint64_t a4,uint64_t a5,uint64_t a6,uint64_t a7,uint64_t a8,
                           uint64_t a9,uint64_t a10,uint64_t a11,uint64_t a12) {
    const cplay_args x={{a4,a5,a6,a7,a8,a9,a10,a11,a12}};
    const sorder_loader loader=sorder_native_loader();
    return cplay_execute((cplay_fn)(void *)(X4P(CPLAY_PLAY)),&loader,interrupt_rng(),self,character,motion,&x,CPLAY_WAIT_MS);
}
/* The instance lookup (slot 15, 0xe68970), 'sync' only (17 Nov). A body's first animation is not started through
 * slot 17 at all while its character has no instance: BodyClass asks slot 15 first (37af70, from 37b6b0) and leaves
 * when it answers none, and it answers none until the loader thread has finished the character. Seen with two
 * clients at a station: of the people created in one tick, some started their first animation a tick later on one
 * client and some on the other (run sw54, ticks 1848..1850), and stayed a tick apart from then on. Here: when the
 * lookup answers none in an admitted frame on the simulation thread and the key's asset is absent, the asset is
 * loaded through the engine's synchronous load (as the play's is) and the lookup asked again; a key that did not
 * load is not tried again in the same tick. Status lookup=installed/absent/loaded. */
#define CPLAY_LOOKUP_SLOT (CPLAY_VTABLE+15u*8u)
typedef void *(*cplay_lookup_fn)(void *self,void **out,uint64_t key,uint64_t a4,uint64_t a5,uint64_t a6);
static int cplay_lookup_installed;
static volatile LONG64 cplay_lookup_absent,cplay_lookup_loaded;
/* Client-local lookups pass (6 Dec, spikes; ON, native_gate_character_view_loads = true restores the loads, an A/B switch).
 * The s15 runs x8/x9 (3 clients, 150 ms): tick 1961/1962 took 157-169 ms on client 1 alone, so on every client: 73
 * synchronous character loads, 106-109 ms of them from 39 lookups in the render scope (view_ui_scope() = render; GameRender
 * on the stack: 37b01f <- 382dec <- 6bf40a <- 3e6c2e <- 751d69, no asking body), while player 1 docked at CZF-533 and its
 * view reached the station's people. What the render asks for is this client's presentation: the other clients never
 * ask, so the load there cannot be what keeps the simulation the same, and the simulation's own lookups (scope none)
 * still load before they answer. In a client-local scope a lookup that X4 answers none (it queued the character on its
 * loader, GetAssetIntern(.., 0, 1)) now returns that answer, as stock X4 does while its loader has not finished: the
 * person is drawn once the file is in. Status view=on:passed. */
static int cplay_view_pass=1;
static uint64_t cplay_view_passed;
static unsigned (*cplay_view_scope_override)(void);   /* tests only */
static uint64_t cplay_lookup_missed_key,cplay_lookup_missed_tick=UINT64_MAX;
/* Testable core: the original and the loader as arguments (NULL: the engine's, read only when a load may follow). */
static void *cplay_lookup_with(cplay_lookup_fn original,const sorder_loader *native_loader,void *self,void **out,uint64_t key,uint64_t a4,
                               uint64_t a5,uint64_t a6) {
    const int live=out && cplay_mode==CPLAY_SYNC && cplay_live(),level=live?cplay_asker_level():CPLAY_LEVEL_NONE;
    if(live && cplay_level_far(level)) {*out=NULL;++cplay_near_masked_lookups;return (void *)out;}   /* none, on every client */
    void *result=original(self,out,key,a4,a5,a6);
    if(live && *out) ++cplay_level_resident[cplay_level_index(level)];
    if(!out || *out || cplay_mode!=CPLAY_SYNC || !cplay_live()) return result;
    if(cplay_noload) {cplay_noload_add(key);return result;}
    if(cplay_lookup_missed_tick==stats.issued && cplay_lookup_missed_key==key) return result;
    const sorder_loader loader=native_loader?*native_loader:sorder_native_loader();
    if(cplay_residency(&loader,key)!=CPLAY_ABSENT) return result;
    if(cplay_view_pass && (cplay_view_scope_override?cplay_view_scope_override():view_ui_scope())!=VIEW_UI_NONE) {++cplay_view_passed;return result;}
    uint32_t us=0;
    InterlockedIncrement64(&cplay_lookup_absent);++cplay_level_absent[cplay_level_index(level)];
    const int got=cplay_load(&loader,key,CPLAY_WAIT_MS,&us,!cplay_near);
    {   /* a row for the lookup's load too (motion 0, result 2 loaded / 3 not), so every sync load and its time is on record */
        cplay_row r;memset(&r,0,sizeof(r));r.tick=stats.issued;r.character=key;r.mode=(uint8_t)cplay_mode;r.load_us=us;
        r.before[0]=CPLAY_ABSENT;r.before[1]=CPLAY_INVALID;r.loaded[0]=got>0?1:2;r.result=got>0?2:3;r.ordinal=UINT32_MAX;r.level=(int8_t)level;r.npc=cplay_asker_id();
        {   /* who asked (measurement): the client-local scope and the innermost image return addresses (9.00 RVAs) */
            uint32_t frames[16];const unsigned n=view_ui_stack(frames,16);const unsigned scope=view_ui_scope();
            r.scope=(uint8_t)scope;if(scope<VIEW_UI_SCOPES) ++cplay_scope_absent[scope];
            for(unsigned i=0;i<n && i<6;i++) r.from[i]=frames[i];
        }
        LONG64 at=InterlockedIncrement64(&cplay_rows)-1;cplay_ring[(uint64_t)at%CPLAY_RING]=r;
    }
    if(got>0) {InterlockedIncrement64(&cplay_lookup_loaded);return original(self,out,key,a4,a5,a6);}
    cplay_lookup_missed_key=key;cplay_lookup_missed_tick=stats.issued;
    return result;
}
static void *cplay_lookup(void *self,void **out,uint64_t key,uint64_t a4,uint64_t a5,uint64_t a6) {
    return cplay_lookup_with((cplay_lookup_fn)(void *)(X4P(CPLAY_LOOKUP)),NULL,self,out,key,a4,a5,a6);
}
/* Main thread, every tick of an admitted session (the MoveWorker joined): every CPLAY_KEEP_TICKS the kept keys asked for. */
static void cplay_keep_frame_with(const sorder_loader *loader,uint64_t tick) {
    if(!cplay_keep_on || !cplay_installed || cplay_mode!=CPLAY_SYNC || boot_phase!=3 || !cplay_keep_count) return;
    if(cplay_keep_last!=UINT64_MAX && tick<cplay_keep_last+CPLAY_KEEP_TICKS) return;
    cplay_keep_last=tick;
    if(!loader->manager || !cplay_keep_get) return;
    for(unsigned i=0;i<cplay_keep_count;) {
        const int state=cplay_residency(loader,cplay_keep_keys[i]);
        if(state==CPLAY_RESIDENT) {cplay_keep_get(loader->manager,cplay_keep_keys[i],0,1);++cplay_keep_touches;++i;continue;}
        ++cplay_keep_dropped;   /* gone (or a key the manager no longer knows): out of the list */
        cplay_keep_keys[i]=cplay_keep_keys[--cplay_keep_count];if(cplay_keep_next>cplay_keep_count) cplay_keep_next=0;
    }
}
static void cplay_keep_frame(uint64_t tick) {
    if(cplay_noload && cplay_noload_count && (cplay_noload_last==UINT64_MAX || tick>=cplay_noload_last+CPLAY_KEEP_TICKS)) {
        cplay_noload_last=tick;const sorder_loader loader=sorder_native_loader();
        for(unsigned i=0;i<cplay_noload_count;i++)
            if(!cplay_noload_seen[i] && cplay_residency(&loader,cplay_noload_keys[i])==CPLAY_RESIDENT) {cplay_noload_seen[i]=1;++cplay_noload_resident;}
    }
    if(!cplay_keep_on || !cplay_keep_count) return;
    const sorder_loader loader=sorder_native_loader();cplay_keep_frame_with(&loader,tick);
}
/* native_gate_character_near_activation: the level an NPC's activation needs for its character (0: cplay_near's). */
static int cplay_near_activation_set(double level) {
    if(!(level>=0.0 && level<=11.0)) return 0;
    cplay_near_activation=(int)level;return 1;
}
/* native_gate_character_near: the attention level a body needs for a character (0: no rule). */
static int cplay_near_set(double level) {
    if(!(level>=0.0 && level<=11.0)) return 0;
    cplay_near=(int)level;
    if(cplay_installed && cplay_mode==CPLAY_SYNC) {   /* armed already: the activation entry now (else at the arm) */
        cplay_activate_install(cplay_near>0);
        if(cplay_near>0 && !cplay_activate_installed) {cplay_near=0;return 0;}
    }
    return 1;
}
/* native_gate_character_keep, before or after arming: 1 on. */
static int cplay_keep(int on) {
    cplay_keep_on=on!=0;if(!cplay_keep_get) cplay_keep_get=(cplay_get_fn)(void *)(X4P(CPLAY_GET_ASSET));
    if(!on) {cplay_keep_count=cplay_keep_next=0;}
    return 1;
}
static void cplay_lookup_install(int on) {
    DWORD old,ignored;
    void *from=on?(void *)(X4P(CPLAY_LOOKUP)):(void *)cplay_lookup,*to=on?(void *)cplay_lookup:(void *)(X4P(CPLAY_LOOKUP));
    if(on==cplay_lookup_installed || !VirtualProtect(X4P(CPLAY_LOOKUP_SLOT),8,PAGE_READWRITE,&old)) return;
    if(InterlockedCompareExchangePointer((void *volatile *)(X4P(CPLAY_LOOKUP_SLOT)),to,from)==from) cplay_lookup_installed=on;
    VirtualProtect(X4P(CPLAY_LOOKUP_SLOT),8,old,&ignored);
}
/* ---- What a body draws for its looks leaves the simulation's word alone (6 Dec, 'sync' only; rooms --apart, fx0 / fx1, gx1 / gx0) ----
 * The runtime-ID word of two clients parted in short bursts (5 Dec: 65 ticks from 12,289, put down to wide drawing then; rc3 wa1,
 * fx1: 9 ticks from 15,972): two people greeted each other on other ticks on each client. Named by a write breakpoint on
 * the word inside every NPC's Move (lockstep_draw_watch.h): the last block of BodyClass::Move 0x380dd0 (0x382514..0x382959), after
 * the body's animation picks and before NPC::Move's draw of the next greeting test's time (+0x5d8, 0x6bc6d7). For a body at
 * attention 9 or more it starts a small animation of its own now and then (0x37c2f0 -> slot 18 of the character manager) and draws
 * the time of the next one (0x382716 -> 0x14de000, stored at the body's state +0x160). It does so only while the float +0x60 of the
 * character instance's data (instance +0x110 -> +0x230) is below 8.0 (0x38257a), and only the body's DRAWING writes that
 * float (0x382a70: 0x3838f2, 0x383a95): each client's own camera decides. One draw more on one client moves the greeting
 * test of that person to another tick there, unseen until a test ends in a greeting.
 * Slot 18 also starts the lipsync of a speaking character (0x37c640), and draws when the motion is not loaded yet (the queue
 * 0x12a4d20, 0x12a4e76): that too is each client's own.
 * Here: slot 18 (its vtable entry) and the call at 0x382716 (its rel32, to a stub on a private page) run with the thread's word
 * set to one derived from it and from the tick, and the word is put back afterwards, also when an exception unwinds. What
 * they start and when is each client's own look, as in stock X4; what the simulation draws next no longer depends on it. Admitted
 * frames on the simulation thread; everything else passes through. No other module's pin covers the call's four bytes.
 * Status apart=armed:overlay calls/drew:idle calls (the calls are a client's own numbers). Stop reason 188. */
#define CPLAY_OVERLAY 0x12a0290u            /* slot 18: an animation beside the body's own */
#define CPLAY_OVERLAY_SLOT (CPLAY_VTABLE+18u*8u)
#define CPLAY_IDLE_BLOCK 0x3826feu          /* ...call 0x14de000; ...mov [state+0x160], the next time */
#define CPLAY_IDLE_BLOCK_SIZE 0x3du
#define CPLAY_IDLE_BLOCK_SHA "d958a52e61c635a6d8bdd438f2b4201a1f92df4d5bb9df45296ecd03fd64b097"
#define CPLAY_IDLE_SITE 0x382716u           /* call 0x14de000 */
#define CPLAY_IDLE_DRAW 0x14de000u          /* double(double mean): an exponential draw from TLS+0x318 */
#define CPLAY_APART_DOMAIN 0x58344c4c4f4f4b53ULL /* "X4LLOOKS" */
typedef uint64_t (*cplay_overlay_fn)(void *,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t);
typedef double (*cplay_idle_fn)(double);
static int cplay_apart;                     /* both in place */
static unsigned char *cplay_idle_page;      /* jmp [rip] -> cplay_idle */
static uint64_t cplay_overlay_calls,cplay_overlay_drew,cplay_idle_calls;
/* The word for the call, derived from the caller's: the same on every client that makes the call. */
static uint64_t cplay_apart_seed(uint64_t caller,unsigned kind) {return lockstep_seed(CPLAY_APART_DOMAIN,stats.issued,caller,kind,0,0);}
static int cplay_apart_live(const uint64_t *word) {return word && cplay_mode==CPLAY_SYNC && cplay_live();}
/* Testable cores: the original and the thread's word as arguments. */
static uint64_t cplay_overlay_with(cplay_overlay_fn original,uint64_t *word,void *self,const uint64_t a[8]) {
    if(!cplay_apart_live(word)) return original(self,a[0],a[1],a[2],a[3],a[4],a[5],a[6],a[7]);
    const uint64_t caller=*word,seed=cplay_apart_seed(caller,0);
    volatile uint64_t result=0;
    ++cplay_overlay_calls;*word=seed;
    __try {result=original(self,a[0],a[1],a[2],a[3],a[4],a[5],a[6],a[7]);}
    __finally {if(*word!=seed) ++cplay_overlay_drew;*word=caller;}
    return result;
}
static double cplay_idle_with(cplay_idle_fn original,uint64_t *word,double mean) {
    if(!cplay_apart_live(word)) return original(mean);
    const uint64_t caller=*word;
    volatile double result=0;
    ++cplay_idle_calls;*word=cplay_apart_seed(caller,1);
    __try {result=original(mean);}
    __finally {*word=caller;}
    return result;
}
static uint64_t cplay_overlay(void *self,uint64_t a1,uint64_t a2,uint64_t a3,uint64_t a4,uint64_t a5,uint64_t a6,uint64_t a7,uint64_t a8) {
    const uint64_t a[8]={a1,a2,a3,a4,a5,a6,a7,a8};   /* the two doubles are on the stack: passed on bit for bit */
    return cplay_overlay_with((cplay_overlay_fn)(void *)(X4P(CPLAY_OVERLAY)),interrupt_rng(),self,a);
}
static double cplay_idle(double mean) {return cplay_idle_with((cplay_idle_fn)(void *)(X4P(CPLAY_IDLE_DRAW)),interrupt_rng(),mean);}
static void cplay_idle_stub(unsigned char *p) {
    static const unsigned char jump[6]={0xff,0x25,0,0,0,0};void *to=(void *)cplay_idle;memcpy(p,jump,6);memcpy(p+6,&to,8);
}
static int32_t cplay_idle_rel(const void *target) {return (int32_t)((intptr_t)target-(intptr_t)(X4P(CPLAY_IDLE_SITE)+5));}
/* The call: 0 X4's, 1 ours, -1 anything else. */
static int cplay_idle_state(void) {
    unsigned char now[5];int32_t d;
    if(!read_local(X4P(CPLAY_IDLE_SITE),now,5) || now[0]!=0xe8) return -1;
    memcpy(&d,now+1,4);
    if(d==cplay_idle_rel(X4P(CPLAY_IDLE_DRAW))) return 0;
    return cplay_idle_page && d==cplay_idle_rel(cplay_idle_page)?1:-1;
}
/* The block around the call (our displacement read as X4's), the draw and slot 18. */
static int cplay_apart_pins(void) {
    unsigned char copy[CPLAY_IDLE_BLOCK_SIZE];
    if(cplay_idle_state()<0 || !read_local(X4P(CPLAY_IDLE_BLOCK),copy,CPLAY_IDLE_BLOCK_SIZE)) return 0;
    const int32_t d=cplay_idle_rel(X4P(CPLAY_IDLE_DRAW));memcpy(copy+(CPLAY_IDLE_SITE-CPLAY_IDLE_BLOCK)+1,&d,4);
    return hash_ok(copy,CPLAY_IDLE_BLOCK_SIZE,CPLAY_IDLE_BLOCK_SHA) &&
           hash_ok(X4P(CPLAY_IDLE_DRAW),0x5fu,"cca73587dce4c90d126c16cd16ffaec2174c462efd5b9acba378ca5e5ceeabd5") &&
           hash_ok(X4P(CPLAY_OVERLAY),0xb6u,"b3f408963cba30530f611b218a74cd4496f8c5622750d0f458a357e13dae4e52");
}
static unsigned char *cplay_idle_alloc(void) {
    const uintptr_t at=(uintptr_t)(X4P(CPLAY_IDLE_SITE))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void *)(sign<0?at-distance:at+distance),0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            const intptr_t d=(intptr_t)p-(intptr_t)(X4P(CPLAY_IDLE_SITE)+5);
            if(d>INT32_MIN+0x1000 && d<INT32_MAX-0x1000) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static int cplay_idle_cas(const void *expected,const void *value) {
    const int32_t e=cplay_idle_rel(expected),v=cplay_idle_rel(value);unsigned char eb[4],vb[4];memcpy(eb,&e,4);memcpy(vb,&v,4);
    return view_cas_bytes(CPLAY_IDLE_SITE+1,eb,vb,4);
}
static int cplay_overlay_swap(void *expected,void *value) {
    DWORD old,ignored;if(!VirtualProtect(X4P(CPLAY_OVERLAY_SLOT),8,PAGE_READWRITE,&old)) return 0;
    void *actual=InterlockedCompareExchangePointer((void *volatile *)(X4P(CPLAY_OVERLAY_SLOT)),value,expected);
    VirtualProtect(X4P(CPLAY_OVERLAY_SLOT),8,old,&ignored);return actual==expected;
}
/* Both back to X4's; a value of someone else's stays. 1 when neither is ours any more. */
static int cplay_apart_restore(void) {
    if(!cplay_apart) return 1;
    int all=1;
    if(cplay_idle_state()==1 && !cplay_idle_cas(cplay_idle_page,X4P(CPLAY_IDLE_DRAW))) all=0;
    if(*(void *volatile *)(X4P(CPLAY_OVERLAY_SLOT))==(void *)cplay_overlay && !cplay_overlay_swap((void *)cplay_overlay,X4P(CPLAY_OVERLAY))) all=0;
    if(all) cplay_apart=0;
    return all;
}
/* Before the first admitted frame (cplay_arm): both or none. */
static int cplay_apart_install(void) {
    DWORD old,ignored;
    if(cplay_apart) return 1;
    if(!cplay_apart_pins() || cplay_idle_state()!=0 || *(void *volatile *)(X4P(CPLAY_OVERLAY_SLOT))!=(void *)(X4P(CPLAY_OVERLAY))) return 0;
    if(!cplay_idle_page) cplay_idle_page=cplay_idle_alloc();
    if(!cplay_idle_page || !VirtualProtect(cplay_idle_page,0x1000,PAGE_READWRITE,&old)) return 0;
    cplay_idle_stub(cplay_idle_page);
    if(!VirtualProtect(cplay_idle_page,0x1000,PAGE_EXECUTE_READ,&ignored)) return 0;
    FlushInstructionCache(GetCurrentProcess(),cplay_idle_page,0x1000);
    cplay_overlay_calls=cplay_overlay_drew=cplay_idle_calls=0;
    if(!cplay_overlay_swap(X4P(CPLAY_OVERLAY),(void *)cplay_overlay)) return 0;
    if(!cplay_idle_cas(X4P(CPLAY_IDLE_DRAW),cplay_idle_page)) {cplay_overlay_swap((void *)cplay_overlay,X4P(CPLAY_OVERLAY));return 0;}
    cplay_apart=1;return 1;
}
static int cplay_apart_owned(void) {
    unsigned char want[14];
    if(!cplay_apart) return 1;
    cplay_idle_stub(want);
    return cplay_idle_state()==1 && !memcmp(cplay_idle_page,want,sizeof(want)) && *(void *volatile *)(X4P(CPLAY_OVERLAY_SLOT))==(void *)cplay_overlay;
}
static int cplay_pins_ok(void) {
    for(unsigned i=0;i<sizeof(cplay_pins)/sizeof(*cplay_pins);i++) if(!hash_ok(X4P(cplay_pins[i].rva),cplay_pins[i].size,cplay_pins[i].sha)) return 0;
    return 1;
}
/* The manager object still has SCharacterBaseClass's vtable (set by the static initializer 0x8f090). */
static int cplay_object_ok(void) {void *vtable=NULL;return read_local(X4P(CPLAY_OBJECT),&vtable,8) && vtable==(void *)(X4P(CPLAY_VTABLE));}
static int cplay_swap(void *expected,void *value) {
    DWORD old,ignored;if(!VirtualProtect(X4P(CPLAY_SLOT),8,PAGE_READWRITE,&old)) return 0;
    void *actual=InterlockedCompareExchangePointer((void *volatile *)(X4P(CPLAY_SLOT)),value,expected);
    VirtualProtect(X4P(CPLAY_SLOT),8,old,&ignored);return actual==expected;
}
/* Before the first admitted frame, on the MoveWorker; an identical rerun after a loading-UI reload is accepted. */
static int cplay_arm(int mode) {
    if(cplay_installed) return stats.active && cplay_mode==mode;
    if((mode!=CPLAY_OBSERVE && mode!=CPLAY_SYNC) || !stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId()!=ui_thread) {
        cplay_stage="guard";return 0;
    }
    if(!cplay_pins_ok()) {cplay_stage="pins";return 0;}
    if(!cplay_object_ok()) {cplay_stage="object";return 0;}
    if(*(void *volatile *)(X4P(CPLAY_SLOT))!=(void *)(X4P(CPLAY_PLAY))) {cplay_stage="slot";return 0;}
    if(mode==CPLAY_SYNC && !cplay_apart_install()) {cplay_stage="apart";return 0;}
    cplay_failures=cplay_rows=cplay_foreign=0;
    cplay_calls=cplay_frame_calls=cplay_native=cplay_resident=cplay_absent=cplay_invalid=cplay_loads=cplay_unloaded=0;
    cplay_load_us=cplay_load_max_us=cplay_keyed=cplay_declined=cplay_draws=cplay_uncounted=cplay_overflow=0;
    cplay_tick=UINT64_MAX;cplay_pair_count=0;cplay_caller_count=0;cplay_mode=mode;cplay_restored=0;
    if(!cplay_swap(X4P(CPLAY_PLAY),(void *)cplay_play)) {cplay_apart_restore();cplay_stage="swap";cplay_mode=CPLAY_OFF;return 0;}
    cplay_installed=1;cplay_stage="armed";
    cplay_lookup_absent=cplay_lookup_loaded=0;cplay_lookup_missed_tick=UINT64_MAX;
    if(mode==CPLAY_SYNC) cplay_lookup_install(1);   /* not there (another value in the entry): the plays work as before */
    if(mode==CPLAY_SYNC && cplay_near>0) {cplay_activate_install(1);if(!cplay_activate_installed) cplay_near=0;}
    return 1;
}
static int cplay_owned(void) {
    if(cplay_activate_installed && *(void *volatile *)(X4P(CPLAY_NPC_VTABLE)+CPLAY_ACTIVATE_SLOT)!=(void *)cplay_activate) return 0;
    return cplay_apart_owned() && (!cplay_installed || *(void *volatile *)(X4P(CPLAY_SLOT))==(void *)cplay_play);
}
/* Main-thread tick check; any failure stops the gate with reason 188. */
static int cplay_check(void) {
    if(InterlockedCompareExchange64(&cplay_failures,0,0)) return 0;
    const char *why=!cplay_owned()?"slot_changed":!cplay_object_ok()?"object_changed":!cplay_pins_ok() || (cplay_apart && !cplay_apart_pins())?"block_changed":NULL;
    return why?cplay_fail(why):1;
}
static void cplay_restore(void) {
    cplay_activate_install(0);
    cplay_lookup_install(0);
    const int apart=cplay_apart_restore();
    if(!cplay_installed) return;
    if(cplay_swap((void *)cplay_play,X4P(CPLAY_PLAY)) && apart) {cplay_installed=0;cplay_restored=1;} /* a foreign value stays */
}
static const char *cplay_mode_name(void) {return cplay_mode==CPLAY_SYNC?"sync":cplay_mode==CPLAY_OBSERVE?"observe":"off";}
static int cplay_row_text(uint64_t index,char *out,size_t cap) {
    LONG64 count=InterlockedCompareExchange64(&cplay_rows,0,0);int n;
    if((LONG64)index>=count) return 0;
    if(count>(LONG64)CPLAY_RING && index<(uint64_t)(count-(LONG64)CPLAY_RING))
        return (n=snprintf(out,cap,"index=%llu evicted=1",(unsigned long long)index))>0 && (size_t)n<cap?n:0;
    const cplay_row *r=&cplay_ring[index%CPLAY_RING];
    static const char state[3]={'a','r','i'},load[3]={'-','l','u'};
    n=snprintf(out,cap,"index=%llu tick=%llu mode=%s ordinal=%u pair=%u character=%016llx motion=%016llx before=%c%c loaded=%c%c load_us=%u "
        "result=%u caller=%016llx seed=%016llx exit=%016llx draws=%lld level=%d scope=%u from=%x,%x,%x,%x,%x,%x npc=%016llx",(unsigned long long)index,(unsigned long long)r->tick,
        r->mode==CPLAY_SYNC?"sync":"observe",r->ordinal,r->pair,(unsigned long long)r->character,(unsigned long long)r->motion,
        state[r->before[0]%3],state[r->before[1]%3],load[r->loaded[0]%3],load[r->loaded[1]%3],r->load_us,r->result,
        (unsigned long long)r->caller,(unsigned long long)r->seed,(unsigned long long)r->exit,r->draws==UINT32_MAX?-1LL:(long long)r->draws,r->level,
        r->scope,r->from[0],r->from[1],r->from[2],r->from[3],r->from[4],r->from[5],(unsigned long long)r->npc);
    return n>0 && (size_t)n<cap?n:0;
}
static void cplay_levels_text(const uint64_t *v,char *out,size_t cap) {
    size_t at=0;out[0]=0;
    for(unsigned i=0;i<13 && at<cap;i++) {int n=snprintf(out+at,cap-at,i?",%llu":"%llu",(unsigned long long)v[i]);if(n<0) break;at+=(size_t)n;}
}
static int cplay_status(char *out,size_t cap) {
    char absent[280],resident[280];cplay_levels_text(cplay_level_absent,absent,sizeof(absent));cplay_levels_text(cplay_level_resident,resident,sizeof(resident));
    int n=snprintf(out,cap,"mode=%s installed=%d frame=%llu calls=%llu frame_calls=%llu native=%llu foreign=%lld resident=%llu absent=%llu "
        "invalid=%llu loads=%llu unloaded=%llu load_us=%llu max_load_us=%llu keyed=%llu declined=%llu draws=%llu uncounted=%llu overflow=%llu "
        "rows=%lld restored=%d stage=%s failures=%lld lookup=%d/%lld/%lld keep=%d:%u:%llu:%llu noload=%u:%u near=%d:%llu:%llu activate=%d:%llu:%d absent=%s resident=%s absent_scope=%llu,%llu,%llu,%llu,%llu,%llu,%llu view=%d:%llu apart=%d:%llu/%llu:%llu",cplay_mode_name(),cplay_installed,(unsigned long long)stats.issued,
        (unsigned long long)cplay_calls,(unsigned long long)(cplay_tick==stats.issued?cplay_frame_calls:0),(unsigned long long)cplay_native,
        (long long)cplay_foreign,(unsigned long long)cplay_resident,(unsigned long long)cplay_absent,(unsigned long long)cplay_invalid,
        (unsigned long long)cplay_loads,(unsigned long long)cplay_unloaded,(unsigned long long)cplay_load_us,(unsigned long long)cplay_load_max_us,
        (unsigned long long)cplay_keyed,(unsigned long long)cplay_declined,(unsigned long long)cplay_draws,(unsigned long long)cplay_uncounted,
        (unsigned long long)cplay_overflow,(long long)cplay_rows,cplay_restored,cplay_stage,(long long)cplay_failures,
        cplay_lookup_installed,(long long)cplay_lookup_absent,(long long)cplay_lookup_loaded,cplay_keep_on,cplay_keep_count,
        (unsigned long long)cplay_keep_touches,(unsigned long long)cplay_keep_dropped,cplay_noload_count,cplay_noload_resident,
        cplay_near,(unsigned long long)cplay_near_masked_lookups,(unsigned long long)cplay_near_masked_plays,cplay_activate_installed,
        (unsigned long long)cplay_activations,cplay_near_activation,absent,resident,
        (unsigned long long)cplay_scope_absent[0],(unsigned long long)cplay_scope_absent[1],(unsigned long long)cplay_scope_absent[2],
        (unsigned long long)cplay_scope_absent[3],(unsigned long long)cplay_scope_absent[4],(unsigned long long)cplay_scope_absent[5],
        (unsigned long long)cplay_scope_absent[6],cplay_view_pass,(unsigned long long)cplay_view_passed,
        cplay_apart,(unsigned long long)cplay_overlay_calls,(unsigned long long)cplay_overlay_drew,(unsigned long long)cplay_idle_calls);
    return n>0 && (size_t)n<cap?n:0;
}
