/* A second session in the same X4 (native_gate_again; norestart-11, 11 Dec 2026): the first session's script values.
 *
 * Every script value of X4 sits in one of about fourteen PROCESS-GLOBAL live lists (heads 0x6cf2800..0x6cf28c8, written
 * inline without a lock), and the save's reference table builder 0xcbd6a0 (GameClass::Save 0x9f0dd0 at 0x9f14d3) walks
 * them ALL: every value with a reference gets an ordinal and is written, not only what the saved state names. What the
 * first session left alive in them stays there through Exit to main menu (165 / 169 objects of a 16,400-step round were
 * left in the owner's game of 11 Dec). A GROUP (Scripts::ScriptGroupRef, type 0x57) keeps raw pointers to its members
 * (+0x38..+0x40), and the teardown freed them: the next save's group writer 0xc9c030 (called at 0xcbeb3e) reads each
 * member's ID at +8 -> both joiners' kept X4 crashed in their first save of the next round (a read of freed memory), and
 * the host's save of the same step held one group nothing named, whose member's old ID named a station of the new game.
 *
 * At the take (gate.again_values(), the probe, at X4's start menu after the teardown, before the next load; the copy
 * whose session is over) every group still listed belongs to the first session (no game is loaded). Each is DETACHED:
 * taken out of the list as its destructor 0xc9b120 does (the previous one's next +0x30 or the head 0x6cf2820, the next
 * one's previous +0x28 or the tail 0x6cf2838), then its own previous and next point at a gate-owned dummy, so that its
 * destructor, if it ever runs, writes only there. The group itself stays as it is (its holder may still release it).
 * Saves never see it again. The other lists are COUNTED (a row per kind: what the first session left), not changed:
 * their values hold IDs or other values, not raw object pointers. */
#pragma once

#define AGV_GROUP_HEAD 0x6cf2820u   /* Scripts::ScriptGroupRef live list: first group (0 = none) */
#define AGV_GROUP_TAIL 0x6cf2838u   /* its last */
#define AGV_GROUP_PREV 0x28u        /* a group's previous group (0 = the first) */
#define AGV_GROUP_NEXT 0x30u        /* a group's next group (0 = the last) */
#define AGV_GROUP_REFS 0x20u        /* its reference pair: listed with a reference while +0x20 - +0x24 > 0 */
#define AGV_GROUP_MEMBERS 0x38u     /* member pointer vector: begin +0x38, end +0x40 */
#define AGV_GROUP_VTABLE 0x2c082f0u  /* Scripts::ScriptGroupRef's virtual table (every listed group's +0) */
#define AGV_WALK_MAX 4000000u       /* a list longer than this is not walked further (a broken link: counted as cut) */
#define AGV_KINDS 15u

/* The lists 0xcbd6a0 walks, in its order: the save type, the head (a 9.00 RVA), the offsets of next and of the reference
 * pair from the listed pointer. */
typedef struct {const char *name;unsigned type,head,next,refs;} agv_kind;
static const agv_kind agv_kinds[AGV_KINDS]={
    {"string",0x54u,0x6cf2878u,0x10u,0u},{"v56",0x56u,0x6cf2850u,0x10u,0u},{"group",0x57u,AGV_GROUP_HEAD,AGV_GROUP_NEXT,AGV_GROUP_REFS},
    {"v58",0x58u,0x6cf2860u,0x10u,0u},{"v59",0x59u,0x6cf28a8u,0x10u,0u},{"v5a",0x5au,0x6cf28b8u,0x10u,0u},{"v5b",0x5bu,0x6cf28c8u,0x10u,0u},
    {"cue",0x5cu,0x6cf2810u,0xc0u,0xb0u},{"v5e",0x5eu,0x6cf2898u,0x10u,0u},{"v5f",0x5fu,0x6cf2830u,0x10u,0u},{"v60",0x60u,0x6cf2840u,0x10u,0u},
    {"v61",0x61u,0x6cf2800u,0x10u,0u},{"v64",0x64u,0x6cf19c8u,0x10u,0u},{"v65",0x65u,0x6cf2888u,0x10u,0u},
    {"aicontext",0x66u,0x6cf2808u,0xb8u,0xa8u},
};
static __attribute__((aligned(16))) unsigned char agv_dummy[0x40];   /* a detached group's previous and next */
static uint32_t agv_listed[AGV_KINDS],agv_held[AGV_KINDS],agv_cut[AGV_KINDS];
static uint32_t agv_groups_detached,agv_group_members,agv_runs;
static const char *agv_refused;   /* why the groups were left as they are (the checks before any write), or NULL */
static uintptr_t agv_region_lo,agv_region_hi;   /* the last readable region found (a list's nodes sit close together) */

static unsigned char *agv_read_pointer(const unsigned char *at) {unsigned char *p;memcpy(&p,at,sizeof(p));return p;}
static void agv_write_pointer(unsigned char *at,const void *p) {memcpy(at,&p,sizeof(p));}

/* bytes at p are committed and readable (never a guard page); an X4 list node is 8-aligned, in user space. */
static int agv_readable(const void *p,size_t bytes) {
    const uintptr_t a=(uintptr_t)p;
    if(!a || (a&7u) || a<0x10000u || a>=0x7ffffffe0000ull) return 0;
    if(a>=agv_region_lo && a+bytes<=agv_region_hi) return 1;
    MEMORY_BASIC_INFORMATION m;
    if(VirtualQuery(p,&m,sizeof(m))!=sizeof(m) || m.State!=MEM_COMMIT || !m.Protect || (m.Protect&(PAGE_NOACCESS|PAGE_GUARD))) return 0;
    const uintptr_t lo=(uintptr_t)m.BaseAddress,hi=lo+m.RegionSize;
    if(a+bytes>hi) return 0;
    agv_region_lo=lo;agv_region_hi=hi;return 1;
}
/* Counts one list: listed, listed with a reference (what a save writes); a node that cannot be read ends it (cut). */
static void agv_count(unsigned k) {
    const agv_kind *d=&agv_kinds[k];uint32_t n=0,held=0;
    const size_t span=(d->next>d->refs?d->next:d->refs+8u)+8u;
    for(unsigned char *at=agv_read_pointer(X4P(d->head));at;at=agv_read_pointer(at+d->next)) {
        if(n>=AGV_WALK_MAX || !agv_readable(at,span)) {agv_cut[k]=1;break;}
        int32_t refs[2];memcpy(refs,at+d->refs,sizeof(refs));
        ++n;if(refs[0]-refs[1]>0) ++held;
    }
    agv_listed[k]=n;agv_held[k]=held;
}
/* Before any write: the group list has the shape X4's own code keeps (the first's previous none, each next's previous the
 * one before, the last the tail, every node readable with ScriptGroupRef's virtual table at +0, a sane count). On any other
 * build or a wrong address this is what stops a write into X4's memory. Answers 1 when the list may be changed. */
static int agv_groups_check(void) {
    unsigned char *const head=X4P(AGV_GROUP_HEAD),*const tail=X4P(AGV_GROUP_TAIL);
    if(!agv_readable(head,8u) || !agv_readable(tail,8u)) {agv_refused="globals";return 0;}
    unsigned char *const first=agv_read_pointer(head),*const last=agv_read_pointer(tail);
    if(!first || !last) {if(first || last) {agv_refused="ends";return 0;} return 1;}
    const unsigned char *const vtable=X4P(AGV_GROUP_VTABLE);
    unsigned char *before=NULL;uint32_t n=0;
    for(unsigned char *at=first;at;at=agv_read_pointer(at+AGV_GROUP_NEXT)) {
        if(++n>AGV_WALK_MAX) {agv_refused="count";return 0;}
        if(!agv_readable(at,AGV_GROUP_MEMBERS+16u)) {agv_refused="node";return 0;}
        if(agv_read_pointer(at)!=vtable) {agv_refused="vtable";return 0;}
        if(agv_read_pointer(at+AGV_GROUP_PREV)!=before) {agv_refused="link";return 0;}
        before=at;
    }
    if(before!=last) {agv_refused="tail";return 0;}
    return 1;
}
/* Every group still listed out of the list (module text), after agv_groups_check. Answers the groups detached. */
static uint32_t agv_detach_groups(void) {
    unsigned char *const head=X4P(AGV_GROUP_HEAD),*const tail=X4P(AGV_GROUP_TAIL);
    uint32_t n=0,members=0;unsigned char *at=agv_read_pointer(head);
    while(at && n<AGV_WALK_MAX) {
        unsigned char *const next=agv_read_pointer(at+AGV_GROUP_NEXT);
        const unsigned char *b=agv_read_pointer(at+AGV_GROUP_MEMBERS),*e=agv_read_pointer(at+AGV_GROUP_MEMBERS+8u);
        if(b && e>b) members+=(uint32_t)((size_t)(e-b)/sizeof(void*));
        agv_write_pointer(head,next);
        if(next) agv_write_pointer(next+AGV_GROUP_PREV,NULL);else agv_write_pointer(tail,NULL);
        agv_write_pointer(at+AGV_GROUP_PREV,agv_dummy);agv_write_pointer(at+AGV_GROUP_NEXT,agv_dummy);
        ++n;at=next;
    }
    agv_groups_detached+=n;agv_group_members+=members;return n;
}
/* gate.again_values(): the counts per kind (before), then the groups detached; once per copy. The row:
 * AGAIN values listed:held per kind, groups detached (their member pointers). */
/* Every head and the group tail must be in the running build's table (lockstep_build_table.h): an RVA it does not hold maps
 * to itself, which on another build names some other global. */
static int agv_mapped(void) {
    const LONG before=x4_unmapped;
    for(unsigned k=0;k<AGV_KINDS;k++) (void)x4_rva(agv_kinds[k].head);
    (void)x4_rva(AGV_GROUP_TAIL);(void)x4_rva(AGV_GROUP_VTABLE);
    return x4_unmapped==before;
}
static int agv_take(char *out,size_t capacity) {
    if(agv_runs++) return snprintf(out,capacity,"again_values=done detached=%u",agv_groups_detached);
    if(!agv_mapped()) return snprintf(out,capacity,"again_values=unmapped first=%x",(unsigned)x4_unmapped_first);
    for(unsigned k=0;k<AGV_KINDS;k++) agv_count(k);
    const uint32_t detached=agv_groups_check()?agv_detach_groups():0u;
    int n=agv_refused?snprintf(out,capacity,"again_values=refused why=%s detached=0",agv_refused):
        snprintf(out,capacity,"again_values=1 detached=%u members=%u",detached,agv_group_members);
    for(unsigned k=0;k<AGV_KINDS && n>0 && (size_t)n<capacity;k++)
        n+=snprintf(out+n,capacity-(size_t)n," %s=%u:%u%s",agv_kinds[k].name,agv_listed[k],agv_held[k],agv_cut[k]?":cut":"");
    return n;
}
