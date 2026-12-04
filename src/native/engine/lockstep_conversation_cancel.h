/* A menu opened on one client and the conversation of now (armed with the conversation owners,
 * lockstep_conversation_owner.h; included before it).
 *
 * X4 has one conversation in the world, simulation state every client holds alike. Opening a menu from the UI first
 * cancels it: Lua's OpenMenu (0x2d46a0) unless its fourth argument keeps the conversation, the menu by name 0x8c82f0
 * through 0x8c85f0 and 0x8c8550, unless their caller keeps it. Each calls ConversationManager::CancelConversation
 * (0x1179b10, (manager, 0)) when [0x38f0a68] is set and the manager [0x38f0a60] is not idle, and opens the menu only
 * when that answers 1. A menu is this client's own: the map a player opens by its key, the options menu of Escape, a
 * menu another menu opens. So player 2 opening the map while player 1 talked ended player 1's conversation on client 2
 * alone, and the clients parted (the Escape case after the crew-hire desync of 3 Dec, lockstep_pilot_death.h).
 *
 * The cancel's entry is hooked; a call from one of those menu opens (told apart by its return address, 9.00 RVAs) is
 * decided from the conversation's owner o (none: slot 1) and this client's slot:
 *   another player's conversation (o != own)  answered 1 without the cancel: the menu opens, the conversation goes on
 *                                               on every client;
 *   this client's own (o == own)                answered 0, nothing cancelled: X4 does not open that menu (its own answer
 *                                               when the cancel fails). The owner ends a conversation by its menus
 *                                               (Lua CancelConversation, replayed for every client).
 * Every other caller (MD's cancel_conversation, the actions, the conversation's own flow, this gate) is X4's own.
 * Pinned (the entry's bytes, and each site a call of it); else off and the status says so. Status cancel=installed/kept/
 * refused/passed. */
#define CVC_ENTRY 0x1179b10u
#define CVC_HEAD 6u
#define CVC_SITES 5u
#define CVC_STUB 0x00u          /* on the page: mov rax,cvc_cancel; jmp rax */
#define CVC_TRAMPOLINE 0x20u    /* the entry's first two instructions, then on at +6 */
static const unsigned cvc_sites[CVC_SITES]={
    0x2d4863u,   /* Lua OpenMenu (0x2d46a0), the keep argument false */
    0x8c8593u,   /* 0x8c8550 (open a menu by name, the menu helper's own keep argument false) */
    0x8c86eeu,0x8c88afu,0x8c8c55u};   /* 0x8c85f0, the menu by name's own branches */
static const unsigned char cvc_head[CVC_HEAD]={0x40,0x53,0x48,0x83,0xec,0x30};   /* push rbx; sub rsp,0x30 */
typedef unsigned char (*cvc_fn)(void *manager,unsigned char force);
static unsigned char *cvc_page;
static unsigned char cvc_patched[5];
static int cvc_installed;
static const char *cvc_why="off";
static cvc_fn cvc_original_test;   /* tests: in place of the trampoline */
static volatile LONG64 cvc_kept,cvc_refused,cvc_passed;
static int view_cas_bytes(unsigned rva,const unsigned char *expected,const unsigned char *value,unsigned n);   /* lockstep_view_points.h */
/* 1 a menu open that keeps another player's conversation, 0 refused (this client's own), -1 X4's own call. */
static int cvc_rule(uintptr_t ret_rva) {
    int site=0;
    for(unsigned i=0;i<CVC_SITES;i++) site|=ret_rva==cvc_sites[i];
    if(!site || !stats.active || GetCurrentThreadId()!=ui_thread) return -1;
    const unsigned owner=cvo_owner_now()?cvo_owner_now():1u,own=stats.slot?stats.slot:1u;
    return owner!=own;
}
static unsigned char cvc_dispatch(uintptr_t ret_rva,void *manager,unsigned char force) {
    const int rule=cvc_rule(ret_rva);
    if(rule==1) {InterlockedIncrement64(&cvc_kept);return 1;}
    if(rule==0) {InterlockedIncrement64(&cvc_refused);return 0;}
    InterlockedIncrement64(&cvc_passed);
    return (cvc_original_test?cvc_original_test:(cvc_fn)(void *)(cvc_page+CVC_TRAMPOLINE))(manager,force);
}
__attribute__((noinline)) static unsigned char cvc_cancel(void *manager,unsigned char force) {
    return cvc_dispatch(X4RB(image,(uintptr_t)__builtin_return_address(0)),manager,force);
}
/* The entry's bytes and every site a call of the entry. */
static int cvc_pins(void) {
    if(!image || !hash_ok(X4P(CVC_ENTRY),CONV_CANCEL_SIZE,CONV_CANCEL_SHA) || memcmp(X4P(CVC_ENTRY),cvc_head,CVC_HEAD)) return 0;
    for(unsigned i=0;i<CVC_SITES;i++) {
        int32_t rel=0;
        if(X4P(cvc_sites[i]-5u)[0]!=0xe8) return 0;
        memcpy(&rel,X4P(cvc_sites[i]-4u),4);
        if(X4REL(cvc_sites[i],rel)!=CVC_ENTRY) return 0;
    }
    return 1;
}
static unsigned char *cvc_alloc_page(void) {
    uintptr_t at=(uintptr_t)(X4P(CVC_ENTRY))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            uintptr_t candidate=sign<0?at-distance:at+distance;
            unsigned char *p=VirtualAlloc((void*)candidate,0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            intptr_t d=(intptr_t)p-(intptr_t)(X4P(CVC_ENTRY));
            if(d>INT32_MIN/2 && d<INT32_MAX/2) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static void cvc_abs_jump(unsigned char *p,const void *target) {p[0]=0x48;p[1]=0xb8;memcpy(p+2,&target,8);p[10]=0xff;p[11]=0xe0;}
/* With the conversation owners' arming (before the first tick, the frame thread). 1: hooked. */
static int cvc_install(void) {
    if(cvc_installed) return 1;
    if(!cvc_pins()) {cvc_why="pins";return 0;}
    if(!cvc_page && !(cvc_page=cvc_alloc_page())) {cvc_why="page";return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(cvc_page,0x1000,PAGE_READWRITE,&old)) {cvc_why="page";return 0;}
    memset(cvc_page,0xcc,0x1000);
    cvc_abs_jump(cvc_page+CVC_STUB,(const void *)cvc_cancel);
    memcpy(cvc_page+CVC_TRAMPOLINE,cvc_head,CVC_HEAD);
    cvc_abs_jump(cvc_page+CVC_TRAMPOLINE+CVC_HEAD,X4P(CVC_ENTRY)+CVC_HEAD);
    if(!VirtualProtect(cvc_page,0x1000,PAGE_EXECUTE_READ,&ignored)) {cvc_why="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),cvc_page,0x1000);
    const int32_t rel=(int32_t)((intptr_t)(cvc_page+CVC_STUB)-(intptr_t)(X4P(CVC_ENTRY)+5));
    cvc_patched[0]=0xe9;memcpy(cvc_patched+1,&rel,4);
    cvc_kept=cvc_refused=cvc_passed=0;
    if(!view_cas_bytes(CVC_ENTRY,cvc_head,cvc_patched,5)) {cvc_why="entry";return 0;}
    cvc_installed=1;cvc_why="-";return 1;
}
static void cvc_restore(void) {
    if(cvc_installed && view_cas_bytes(CVC_ENTRY,cvc_patched,cvc_head,5)) {cvc_installed=0;cvc_why="off";}
    else if(cvc_installed) cvc_why="restore";
}
/* 1 while the entry is ours (or the guard is off). */
static int cvc_intact(void) {return !cvc_installed || !memcmp(X4P(CVC_ENTRY),cvc_patched,5);}
