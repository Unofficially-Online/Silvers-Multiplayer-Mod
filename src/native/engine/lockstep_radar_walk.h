/* The radar scan's search for its objects, the same answer for less: native_gate_radar_walk = true | 'check' (default off until
 * proven live; a client's own choice).
 *
 * The Gravidar's sector scan 0x10b34c0 gathers a zone's radar objects by walking the zone's published view cache (the bank off
 * the MoveWorker, object+0xf0 + bank*0x80: a child vector per object), asking two filters about every child: X4's walk
 * 0x85dbe0(component, vector, accept, descend, clear), called once for each child of the zone (0x10b3770). In a two-player
 * battle (6 Dec, hotfix X4, stack samples of the thread) that walk is 2.4 of the radar thread's 5.1 ms per step, and nearly
 * all of it is three loads that miss every cache: a child's vtable (1.4 ms), its own child vector and the vector's entries.
 *
 * Here that one call goes to the same walk written so that the processor fetches ahead: while a child is looked at, the
 * first lines of the children a few places on are on their way, then their child vectors, then those vectors' first
 * entries. The filters are X4's, asked through their vtables, the same questions in the same order; what is accepted goes
 * into X4's vector the same way (its own growth 0x126820). So the vector is the same, and with it everything the scan does.
 * 'check': X4's own walk fills the vector, this one a vector of its own, and the two are compared; a difference counts
 * (bad=) and ends the module's use for the session.
 *
 * The call's five bytes by one CAS; the walk's code is pinned; other modules' pins read X4's bytes (fp_patch_view). Checked
 * at every gate tick: a changed site ends nothing (nothing simulated depends on who walks), it is counted (failures=).
 * Restored at the stop. Status RADAR_WALK: installed, mode, stage, walks, children, taken, checked, bad, failures. */
#define RWALK_SITE 0x10b3770u          /* call 0x85dbe0 in the Gravidar's sector scan 0x10b34c0 */
#define RWALK_WALK 0x85dbe0u
#define RWALK_WALK_SIZE 0x11eu
/* The SHA-256 of the walk with its three addresses (rwalk_masks: the bank words, the growth) as zeros: the same in both X4 builds, so
 * it needs no row of the build table. In two halves: the table's tool takes a whole one for a pin of the image. */
#define RWALK_WALK_SHA "4a0737f79264c5c94ce1b73ac75c37bb" "08dd38a54b6e4b1b5cb1629c0f9fecae"
static const unsigned rwalk_masks[3]={0x3c,0x48,0xc9};
#define RWALK_GROW 0x126820u           /* a vector of pointers, full: (vector, place, &value) */
#define RWALK_BANK 0x38f4eb4u          /* g_ComponentViewCacheIndex, and the MoveWorker's own */
#define RWALK_BANK_MOVER 0x38f4ee0u
#define RWALK_CHILDREN 0xf0u
#define RWALK_PAGE 0x1000u
#define RWALK_CHECK_MAX 65536u
enum {RWALK_OFF,RWALK_ON,RWALK_CHECK};
typedef struct {void **begin,**end,**room;} rwalk_vector;
typedef struct {void *filter;unsigned char after;} rwalk_descend;   /* +8: 0 asks before the accept filter (and drops the child), else after it (its children only) */
typedef unsigned char (*rwalk_filter_fn)(void *,void *);
typedef void (*rwalk_grow_fn)(rwalk_vector *,void **,void **);
typedef void (*rwalk_fn)(void *,rwalk_vector *,void *,rwalk_descend *,unsigned char);
static unsigned char *rwalk_page;static unsigned char rwalk_original[5],rwalk_patched[5];
static volatile LONG rwalk_any,rwalk_mode;
static int rwalk_installed,rwalk_restored,rwalk_intact;static const char *rwalk_stage="idle";
static volatile LONG64 rwalk_walks,rwalk_children,rwalk_taken,rwalk_checked,rwalk_bad;static uint64_t rwalk_failures;
static rwalk_grow_fn rwalk_grow_test;  /* tests only: in place of 0x126820 */
static rwalk_fn rwalk_native_test;     /* tests only: in place of 0x85dbe0 */
static int rwalk_bank_test=-1;         /* tests only: the bank */
static void *rwalk_own[RWALK_CHECK_MAX];   /* check mode: this walk's vector (the radar thread's alone) */

static int rwalk_overlaps(const void *source,size_t bytes) {
    if(!*(volatile LONG*)&rwalk_any || !image || !source || !bytes) return 0;
    const unsigned char *p=source,*at=X4P(RWALK_SITE);return p<at+5 && p+bytes>at;
}
static void rwalk_unpatch_copy(const void *source,void *copy,size_t bytes) {
    if(!rwalk_overlaps(source,bytes)) return;
    const unsigned char *p=source,*at=X4P(RWALK_SITE);
    const size_t lo=at<p?(size_t)(p-at):0,hi=at+5>p+bytes?(size_t)(p+bytes-at):5;
    unsigned char *c=(unsigned char*)copy+(at+lo-p);
    if(!memcmp(c,rwalk_patched+lo,hi-lo)) memcpy(c,rwalk_original+lo,hi-lo);
}
static inline unsigned char rwalk_ask(void *filter,void *object) {return ((rwalk_filter_fn)(*(void***)filter)[3])(filter,object);}
static inline void rwalk_push(rwalk_vector *v,void *object,int own) {
    if(v->end!=v->room) {*v->end++=object;return;}
    if(own) {++v->end;return;}   /* check mode past its own room: counted by the difference */
    void *value=object;
    (rwalk_grow_test?rwalk_grow_test:(rwalk_grow_fn)(void*)(X4P(RWALK_GROW)))(v,v->end,&value);
}
/* The children ahead of place i: the object's two lines, its vector's first entries, the first of those objects. Every load here is
 * one the walk makes itself a moment later (the entries of a vector between its begin and end are objects or NULL), but only of
 * lines already asked for; the last stage reads the vector's first entry only when it has one. */
static inline void rwalk_ahead(void **at,void **end,size_t bank) {
    if(at+8<end && at[8]) {__builtin_prefetch(at[8]);__builtin_prefetch((unsigned char*)at[8]+RWALK_CHILDREN+bank);}
    if(at+4<end && at[4]) __builtin_prefetch(*(void**)((unsigned char*)at[4]+RWALK_CHILDREN+bank));
    if(at+2<end && at[2]) {
        void **const b=*(void***)((unsigned char*)at[2]+RWALK_CHILDREN+bank),**const e=*(void***)((unsigned char*)at[2]+RWALK_CHILDREN+8+bank);
        if(b!=e && b[0]) {__builtin_prefetch(b[0]);__builtin_prefetch((unsigned char*)b[0]+RWALK_CHILDREN+bank);}
    }
}
static void rwalk_run(void *component,rwalk_vector *out,void *accept,rwalk_descend *descend,size_t bank,int own,LONG64 *children,LONG64 *taken) {
    void **at=*(void***)((unsigned char*)component+RWALK_CHILDREN+bank),**const end=*(void***)((unsigned char*)component+RWALK_CHILDREN+8+bank);
    for(void **p=at;p<end && p<at+8;p++) if(*p) {__builtin_prefetch(*p);__builtin_prefetch((unsigned char*)*p+RWALK_CHILDREN+bank);}
    for(;at!=end;at++) {
        void *const child=*at;
        rwalk_ahead(at,end,bank);
        if(!child) continue;
        ++*children;
        if(descend && !descend->after && rwalk_ask(descend->filter,child)) continue;
        if(rwalk_ask(accept,*at)) {rwalk_push(out,*at,own);++*taken;}
        if(descend && descend->after && rwalk_ask(descend->filter,*at)) continue;
        rwalk_run(*at,out,accept,descend,bank,own,children,taken);
    }
}
static size_t rwalk_bank(void) {
    if(rwalk_bank_test>=0) return (size_t)rwalk_bank_test<<7;
    void **tls=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    const uint32_t mover=*(uint32_t*)((unsigned char*)tls[0]+0x314);
    return (size_t)*(volatile uint32_t*)(X4P(mover?RWALK_BANK_MOVER:RWALK_BANK))<<7;
}
/* The scan's call. */
static __attribute__((noinline)) void rwalk_entry(void *component,rwalk_vector *out,void *accept,rwalk_descend *descend,unsigned char clear) {
    const rwalk_fn native=rwalk_native_test?rwalk_native_test:(rwalk_fn)(void*)(X4P(RWALK_WALK));
    const LONG mode=rwalk_mode;LONG64 children=0,taken=0;
    if(mode==RWALK_OFF) {native(component,out,accept,descend,clear);return;}
    InterlockedIncrement64(&rwalk_walks);
    if(mode==RWALK_ON) {
        if(clear) out->end=out->begin;
        rwalk_run(component,out,accept,descend,rwalk_bank(),0,&children,&taken);
    } else {
        rwalk_vector mine={rwalk_own,rwalk_own,rwalk_own+RWALK_CHECK_MAX};
        rwalk_run(component,&mine,accept,descend,rwalk_bank(),1,&children,&taken);
        const size_t had=clear?0:(size_t)(out->end-out->begin);
        native(component,out,accept,descend,clear);
        const size_t n=(size_t)(out->end-out->begin)-had;
        InterlockedIncrement64(&rwalk_checked);
        if((LONG64)n!=taken || (n<=RWALK_CHECK_MAX && memcmp(out->begin+had,rwalk_own,n*sizeof(void*)))) {
            InterlockedIncrement64(&rwalk_bad);InterlockedExchange(&rwalk_mode,RWALK_OFF);rwalk_stage="differs";++rwalk_failures;
        }
    }
    InterlockedExchangeAdd64(&rwalk_children,children);InterlockedExchangeAdd64(&rwalk_taken,taken);
}
/* X4's walk as it was read: its code, and that its three addresses are the ones this module uses. */
static int rwalk_pinned(void) {
    unsigned char copy[RWALK_WALK_SIZE];char hex[65];const unsigned char *const at=X4P(RWALK_WALK);
    const unsigned char *const target[3]={X4P(RWALK_BANK),X4P(RWALK_BANK_MOVER),X4P(RWALK_GROW)};
    memcpy(copy,at,sizeof(copy));
    for(unsigned i=0;i<3;i++) {
        int32_t d;memcpy(&d,copy+rwalk_masks[i],4);
        if(at+rwalk_masks[i]+4+d!=target[i]) return 0;
        memset(copy+rwalk_masks[i],0,4);
    }
    return digest_hex(copy,sizeof(copy),hex) && !strcmp(hex,RWALK_WALK_SHA);
}
static unsigned char *rwalk_alloc_page(void) {
    const uintptr_t at=(uintptr_t)(X4P(RWALK_SITE))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),RWALK_PAGE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            const intptr_t d=(intptr_t)p-(intptr_t)(X4P(RWALK_SITE)+5);
            if(d>INT32_MIN+0x10000 && d<INT32_MAX-0x10000) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static int rwalk_arm(int mode) {
    if(rwalk_installed) {if(mode!=RWALK_ON && mode!=RWALK_CHECK) return 0;if(!rwalk_failures) InterlockedExchange(&rwalk_mode,mode);return 1;}
    if((mode!=RWALK_ON && mode!=RWALK_CHECK) || !stats.active || !image || GetCurrentThreadId()!=ui_thread) {rwalk_stage="state";return 0;}
    int32_t rel=(int32_t)((intptr_t)(X4P(RWALK_WALK))-(intptr_t)(X4P(RWALK_SITE)+5));
    rwalk_original[0]=0xe8;memcpy(rwalk_original+1,&rel,4);
    if(memcmp(X4P(RWALK_SITE),rwalk_original,5) || !rwalk_pinned()) {pin_failed_rva=RWALK_SITE;rwalk_stage="pins";return 0;}
    DWORD old;
    if(!rwalk_page && !(rwalk_page=rwalk_alloc_page())) {rwalk_stage="page";return 0;}
    if(!VirtualProtect(rwalk_page,RWALK_PAGE,PAGE_READWRITE,&old)) {rwalk_stage="page";return 0;}
    void *entry=(void*)rwalk_entry;static const unsigned char jump[6]={0xff,0x25,0,0,0,0};   /* jmp [rip]: no frame of its own */
    memset(rwalk_page,0xcc,0x40);memcpy(rwalk_page,jump,6);memcpy(rwalk_page+6,&entry,8);
    if(!VirtualProtect(rwalk_page,RWALK_PAGE,PAGE_EXECUTE_READ,&old)) {rwalk_stage="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),rwalk_page,0x40);
    rel=(int32_t)((intptr_t)rwalk_page-(intptr_t)(X4P(RWALK_SITE)+5));rwalk_patched[0]=0xe8;memcpy(rwalk_patched+1,&rel,4);
    rwalk_failures=0;rwalk_restored=0;InterlockedExchange(&rwalk_mode,mode);InterlockedExchange(&rwalk_any,1);
    if(!view_cas_bytes(RWALK_SITE,rwalk_original,rwalk_patched,5)) {InterlockedExchange(&rwalk_any,0);rwalk_stage="cas";return 0;}
    rwalk_installed=rwalk_intact=1;rwalk_stage="armed";return 1;
}
/* Every gate tick: a site that is no longer ours is counted once. */
static void rwalk_check(void) {
    if(!rwalk_installed || !rwalk_intact || !memcmp(X4P(RWALK_SITE),rwalk_patched,5)) return;
    rwalk_intact=0;rwalk_stage="site_changed";++rwalk_failures;
}
/* The stop: X4's call back; the page stays (the radar thread may be in the walk). */
static void rwalk_restore(void) {
    if(!rwalk_installed) return;
    InterlockedExchange(&rwalk_mode,RWALK_OFF);
    if(memcmp(X4P(RWALK_SITE),rwalk_original,5) && !view_cas_bytes(RWALK_SITE,rwalk_patched,rwalk_original,5)) {rwalk_stage="restore_foreign";rwalk_intact=0;return;}
    InterlockedExchange(&rwalk_any,0);rwalk_installed=0;rwalk_restored=1;rwalk_stage="restored";
}
static int rwalk_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"installed=%d mode=%s intact=%d stage=%s walks=%lld children=%lld taken=%lld checked=%lld bad=%lld failures=%llu restored=%d",
        rwalk_installed,rwalk_mode==RWALK_ON?"on":rwalk_mode==RWALK_CHECK?"check":"off",rwalk_intact,rwalk_stage,(long long)rwalk_walks,(long long)rwalk_children,
        (long long)rwalk_taken,(long long)rwalk_checked,(long long)rwalk_bad,(unsigned long long)rwalk_failures,rwalk_restored);
    return n>0 && (size_t)n<capacity?n:0;
}
