/* X4's input feedback for the player whose input it is (with native_gate_speech_local, a session default; Windows gate).
 *
 * X4 answers an input with feedback on this PC: U::InputFeedbackManager's three entries (actions 0x1257950, states
 * 0x1257a20, held keys 0x1257b00; the manager [0x6cf1890]) look the input up in this PC's feedback settings (a text
 * option and a voice option, both 1 or less: nothing) and call the worker 0x1257ca0 (manager, line, text option, voice
 * option, data, value). The worker shows the line's text when the manager's state +0x100 is 2 or 4 (text option 2: a
 * ticker message; 3: the HUD's line) and, when that state is 3 or 4 and the voice option is 2, asks the universe
 * player's speaker (0x703ac0 among the player's children: its computer) to speak the line (page 20234, Speak 0x55c750 ->
 * the request 0x561a10). Every client replays every slot's inputs, so another player's input showed its ticker and
 * spoke its line on every client: the container magnet (3 Dec: "Container Magnet deactivated" on a client whose player
 * held its key), docking requests (4 Dec: they showed on both players' screens; the dock key's notice 0x71b256 ->
 * 0x1257950), the cover and stance keys before lockstep_cover_slots.h took them.
 *
 * The worker's entry jumps here (its first instruction runs from a trampoline on this module's page). A call belongs to
 * the player whose input runs now: inside slot k's scope (pstk_scope_slot) slot k's, in the gate's replay of the step
 * outside every scope (slot 1's stock record, the UI replay of slot 1, the probe's own calls of stock functions:
 * pstk_replay_phase, uirep_replaying) slot 1's. Every other call passes as it came: this client's own UI (its menus'
 * TriggerInputFeedback 0x1bd050: travel mode, SETA, chat, a platform's undock; its presentation scope), and the
 * simulation outside the replay.
 *   - the input's own client (or a slot-less session): X4's worker with its text option as it came;
 *   - every other client, and a hot joiner while it catches up: X4's worker with the text option 0, so no ticker and no
 *     HUD line on this screen.
 * No voice in a session, on any client and for any call (the voice option 0): the speaker's queue, its lines and their
 * timers are simulation state (SpeakFinishedEvent, event_speak_finished cues, the lines' runtime IDs:
 * lockstep_speak_timer.h), and whether X4 speaks a feedback line is this PC's own option (Settings: Input feedback off /
 * text / voice / text and voice, the manager's state 1..4, and each input's own voice option): a client whose player
 * chose voice queued lines the others did not. Counted (voiced=: the calls whose line X4 would have spoken here). In
 * case a line is still asked for during a call, its speaker is noted for the input's player (spl_input_owner, read by
 * spl_queue_note, lockstep_speech_local.h): heard and subtitled on that player's client alone. The text part reaches no
 * simulation draw (9.00: no RNG call and no thread word below it); every call through here still compares the
 * thread's simulation word before and after (drew=), on every client.
 * Pinned: the worker's first 0x29 bytes (to mov r12d,r8d: the text option), its two text tests (cmp r12d,2 / cmp r12d,3),
 * its two reads of the manager's state, its voice test (cmp r9d,2), and each entry's call of it; else nothing is
 * installed (why=pins) and X4 shows every input on every client as before. Stop restores the entry by CAS.
 * Status (gate.speech_local_status) feedback=installed/own/held/passed/voiced (left out)/drew; rows INPUT_FEEDBACK (with the
 * speech rows): the tick, the slot, own/held/passed, the entry's site and its caller, the line, the options, the state. */
#define IFB_WORKER 0x1257ca0u
#define IFB_HEAD_SIZE 0x29u
#define IFB_FIRST 5u                 /* mov [rsp+0x10],rbx: the trampoline's copy */
#define IFB_MANAGER 0x6cf1890u
#define IFB_STATE 0x100u             /* the manager's state: 2 or 4 text, 3 or 4 voice */
#define IFB_STUB 0x00u               /* on the page: mov rax,ifb_worker; jmp rax */
#define IFB_TRAMPOLINE 0x20u         /* the first instruction, then on at +5 */
#define IFB_ROWS 64u
static const unsigned char ifb_head[IFB_HEAD_SIZE]={
    0x48,0x89,0x5c,0x24,0x10,0x44,0x89,0x4c,0x24,0x20,0x48,0x89,0x4c,0x24,0x08,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,
    0x41,0x57,0x48,0x8d,0x6c,0x24,0x80,0x48,0x81,0xec,0x80,0x01,0x00,0x00,0x45,0x8b,0xe0};
static const struct {unsigned rva,n;unsigned char bytes[6];} ifb_tests[5]={
    {0x1257e79u,4,{0x41,0x83,0xfc,0x02}},               /* cmp r12d,2: the ticker */
    {0x1257f59u,4,{0x41,0x83,0xfc,0x03}},               /* cmp r12d,3: the HUD's line */
    {0x1257fe6u,4,{0x41,0x83,0xf9,0x02}},               /* cmp r9d,2: the voice option */
    {0x1257cd2u,6,{0x8b,0x81,0x00,0x01,0x00,0x00}},     /* mov eax,[rcx+0x100]: the state, before the text */
    {0x1257fd8u,6,{0x8b,0x81,0x00,0x01,0x00,0x00}}};    /* the same before the voice */
static const unsigned ifb_entry_calls[3]={0x12579fcu,0x1257adcu,0x1257c6bu};   /* in 0x1257950, 0x1257a20, 0x1257b00 */
typedef void (*ifb_worker_fn)(void *manager,int line,int text,int voice,void *data,float value);
static unsigned char *ifb_page;
static unsigned char ifb_patched[5];
static int ifb_installed;
static const char *ifb_why="off";
static ifb_worker_fn ifb_original_test;   /* tests: in place of the trampoline */
static unsigned (*ifb_owner_test)(void);  /* tests: the call's slot */
static uint64_t *(*ifb_word_test)(void);  /* tests: the thread's simulation word */
static volatile LONG64 ifb_own,ifb_held,ifb_passed,ifb_voiced,ifb_drew;
typedef struct {uint64_t tick;uint32_t site,caller;int32_t line;uint8_t owner,kind,text,voice,state,drew;} ifb_row_t;
static ifb_row_t ifb_rows[IFB_ROWS];
static volatile LONG64 ifb_rows_written;
static LONG64 ifb_rows_read;
static int view_cas_bytes(unsigned rva,const unsigned char *expected,const unsigned char *value,unsigned n);   /* lockstep_view_points.h */
/* The slot whose input this call answers; 0: not a replayed input (passes as it came). */
static unsigned ifb_owner(void) {
    if(ifb_owner_test) return ifb_owner_test();
    if(!stats.active || GetCurrentThreadId()!=ui_thread) return 0;
    if(pstk_scope_slot) return pstk_scope_slot;
    if(InterlockedCompareExchange(&pres_open,0,0)) return 0;
    if(InterlockedCompareExchange(&uirep_replaying,0,0) || InterlockedCompareExchange(&pstk_replay_phase,0,0)) return 1;
    return 0;
}
static void ifb_row(uintptr_t site,uintptr_t caller,unsigned owner,unsigned kind,int line,int text,int voice,unsigned state,int drew) {
    const LONG64 at=InterlockedIncrement64(&ifb_rows_written)-1;
    ifb_row_t *r=&ifb_rows[(uint64_t)at%IFB_ROWS];
    const uintptr_t base=(uintptr_t)image;
    r->tick=stats.issued;r->owner=(uint8_t)owner;r->kind=(uint8_t)kind;r->line=line;r->text=(uint8_t)text;r->voice=(uint8_t)voice;
    r->state=(uint8_t)state;r->drew=(uint8_t)drew;
    r->site=base && site>=base && site<X4B(base,0x6fa9000u)?(uint32_t)X4RB(base,site):0u;
    r->caller=base && caller>=base && caller<X4B(base,0x6fa9000u)?(uint32_t)X4RB(base,caller):0u;
}
static void ifb_dispatch(uintptr_t site,uintptr_t caller,void *manager,int line,int text,int voice,void *data,float value) {
    const ifb_worker_fn original=ifb_original_test?ifb_original_test:(ifb_worker_fn)(void*)(ifb_page+IFB_TRAMPOLINE);
    uint32_t state=0;(void)(manager && read_local((unsigned char*)manager+IFB_STATE,&state,4));
    const unsigned owner=ifb_owner();
    const int session=stats.active!=0;
    if(session && line && voice==2 && (state==3u || state==4u)) InterlockedIncrement64(&ifb_voiced);   /* left out */
    if(!owner) {
        InterlockedIncrement64(&ifb_passed);
        if(session && GetCurrentThreadId()==ui_thread) ifb_row(site,caller,0,2,line,text,voice,state,0);
        original(manager,line,text,session?0:voice,data,value);return;
    }
    const unsigned own=stats.slot?stats.slot:1u;
    const int held=owner!=own || spl_catching_up();
    uint64_t *word=ifb_word_test?ifb_word_test():actor_all_tls_rng();
    const uint64_t before=word?*word:0;
    const unsigned outer=spl_input_owner;spl_input_owner=owner;   /* the voice line's speaker: the input's player's */
    original(manager,line,held?0:text,session?0:voice,data,value);
    spl_input_owner=outer;
    const int drew=word && *word!=before;
    if(drew) InterlockedIncrement64(&ifb_drew);
    InterlockedIncrement64(held?&ifb_held:&ifb_own);
    ifb_row(site,caller,owner,held?1u:0u,line,text,voice,state,drew);
}
/* X4's worker comes here (the stub's jump): the entry it returns to, and that entry's caller (the input). */
__attribute__((noinline)) static void ifb_worker(void *manager,int line,int text,int voice,void *data,float value) {
    const uintptr_t site=(uintptr_t)__builtin_return_address(0);uintptr_t caller=0;
    if(image && !ifb_original_test) {
        void *frames[6];const USHORT got=unwind_capture(0,6,frames,NULL);
        for(USHORT i=0,seen=0;i<got;i++) {
            const uintptr_t f=(uintptr_t)frames[i];
            if(f<(uintptr_t)image || f>=(uintptr_t)X4P(0x6fa9000u)) continue;
            if(seen++) {caller=f;break;}   /* the first in the image is the entry (site), the next its caller */
        }
    }
    ifb_dispatch(site,caller,manager,line,text,voice,data,value);
}
static int ifb_pins_at(const unsigned char *base) {
    unsigned char b[IFB_HEAD_SIZE];
    if(!base || !read_local(X4B(base,IFB_WORKER),b,IFB_HEAD_SIZE) || memcmp(b,ifb_head,IFB_HEAD_SIZE)) return 0;
    for(unsigned i=0;i<sizeof(ifb_tests)/sizeof(ifb_tests[0]);i++)
        if(!read_local(X4B(base,ifb_tests[i].rva),b,ifb_tests[i].n) || memcmp(b,ifb_tests[i].bytes,ifb_tests[i].n)) return 0;
    for(unsigned i=0;i<3;i++) {
        int32_t rel=0;
        if(!read_local(X4B(base,ifb_entry_calls[i]),b,5) || b[0]!=0xe8) return 0;
        memcpy(&rel,b+1,4);
        if(X4REL(ifb_entry_calls[i]+5u,rel)!=IFB_WORKER) return 0;
    }
    return 1;
}
static unsigned char *ifb_alloc_page(void) {
    const uintptr_t at=(uintptr_t)(X4P(IFB_WORKER))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            const intptr_t d=(intptr_t)p-(intptr_t)(X4P(IFB_WORKER));
            if(d>INT32_MIN/2 && d<INT32_MAX/2) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static void ifb_abs_jump(unsigned char *p,const void *target) {p[0]=0x48;p[1]=0xb8;memcpy(p+2,&target,8);p[10]=0xff;p[11]=0xe0;}
/* With speech_local's lines (lockstep_speech_local.h spl_lines_install: the game's thread, the session's first steps). */
static int ifb_install(void) {
    if(ifb_installed) return 1;
    if(!image || !ifb_pins_at(image)) {ifb_why="pins";return 0;}
    if(!ifb_page && !(ifb_page=ifb_alloc_page())) {ifb_why="page";return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(ifb_page,0x1000,PAGE_READWRITE,&old)) {ifb_why="page";return 0;}
    memset(ifb_page,0xcc,0x1000);
    ifb_abs_jump(ifb_page+IFB_STUB,(const void *)ifb_worker);
    memcpy(ifb_page+IFB_TRAMPOLINE,ifb_head,IFB_FIRST);
    ifb_abs_jump(ifb_page+IFB_TRAMPOLINE+IFB_FIRST,X4P(IFB_WORKER)+IFB_FIRST);
    if(!VirtualProtect(ifb_page,0x1000,PAGE_EXECUTE_READ,&ignored)) {ifb_why="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),ifb_page,0x1000);
    const int32_t rel=(int32_t)((intptr_t)(ifb_page+IFB_STUB)-(intptr_t)(X4P(IFB_WORKER)+5));
    ifb_patched[0]=0xe9;memcpy(ifb_patched+1,&rel,4);
    ifb_own=ifb_held=ifb_passed=ifb_voiced=ifb_drew=0;ifb_rows_written=ifb_rows_read=0;
    if(!view_cas_bytes(IFB_WORKER,ifb_head,ifb_patched,5)) {ifb_why="entry";return 0;}
    ifb_installed=1;ifb_why="-";return 1;
}
static void ifb_restore(void) {
    if(ifb_installed && view_cas_bytes(IFB_WORKER,ifb_patched,ifb_head,5)) {ifb_installed=0;ifb_why="off";}
    else if(ifb_installed) ifb_why="restore";   /* the page stays: a call inside the trampoline finishes there */
}
static int ifb_intact(void) {return !ifb_installed || !memcmp(X4P(IFB_WORKER),ifb_patched,5);}
static int ifb_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity," feedback=%d/%lld/%lld/%lld/%lld/%lld intact=%d why=%s",ifb_installed,(long long)ifb_own,(long long)ifb_held,
                         (long long)ifb_passed,(long long)ifb_voiced,(long long)ifb_drew,ifb_intact(),ifb_why);
    return n>0 && (size_t)n<capacity?n:0;
}
/* The rows since the last call, one per line: INPUT_FEEDBACK tick= slot= kind=own|held|passed site= caller= line= text=
 * voice= state= drew=. */
static int ifb_rows_text(char *out,size_t capacity) {
    size_t n=0;static const char *const kinds[3]={"own","held","passed"};
    const LONG64 written=InterlockedCompareExchange64(&ifb_rows_written,0,0);
    if(written-ifb_rows_read>(LONG64)IFB_ROWS) ifb_rows_read=written-(LONG64)IFB_ROWS;
    if(capacity) out[0]=0;
    while(ifb_rows_read<written && n+200<capacity) {
        const ifb_row_t r=ifb_rows[(uint64_t)ifb_rows_read%IFB_ROWS];
        const int w=snprintf(out+n,capacity-n,"INPUT_FEEDBACK tick=%llu slot=%u kind=%s site=%x caller=%x line=%d text=%u voice=%u state=%u drew=%u\n",
                             (unsigned long long)r.tick,r.owner,kinds[r.kind<3?r.kind:2],r.site,r.caller,r.line,r.text,r.voice,r.state,r.drew);
        if(w<=0 || (size_t)w>=capacity-n) break;
        n+=(size_t)w;++ifb_rows_read;
    }
    return (int)n;
}
