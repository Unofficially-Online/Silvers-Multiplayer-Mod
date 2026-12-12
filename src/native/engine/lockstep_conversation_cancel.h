/* A menu opened on one client and the conversation of now (armed with the conversation owners,
 * lockstep_conversation_owner.h; included before it).
 *
 * X4 has one conversation in the world, simulation state every client holds alike. Opening a menu from the UI first
 * cancels it: Lua's OpenMenu (0x2d46a0) unless its fourth argument keeps the conversation, the menu by name 0x8c82f0
 * through 0x8c85f0 and 0x8c8550, unless their caller keeps it, and the interact menu (0xaf3f20, "enterInteractMenu": its
 * key's action 0xafc0e0, a click through the UI controller, 0xaecb60). Each calls ConversationManager::CancelConversation
 * (0x1179b10, (manager, 0)) when [0x38f0a68] is set and the manager [0x38f0a60] is not idle, and opens the menu only
 * when that answers 1. A menu is this client's own: the map a player opens by its key, the options menu of Escape, a
 * menu another menu opens. So player 2 opening the map while player 1 talked ended player 1's conversation on client 2
 * alone, and the clients parted (the Escape case after the crew-hire desync of 3 Dec, lockstep_pilot_death.h). The
 * interact menu was not among the sites until 10 Dec: player 1 opened it while the NPC's answer still played, the line
 * was cut and the conversation ended on player 1's client only, on the other when the line ran out (MD's finished event
 * 11 steps apart, the runtime IDs of its reaction apart for good). Two player actions open a menu the same way and run
 * on the clicking client only (lockstep_ui_compslot.h: X4's own execute on the capturing client, no event): the
 * transporter room's terminal (U::ActivateTransporterRoomAction 0x35d5c0, TransporterMenu) and a hackable control panel
 * (U::HackPanelAction 0x362b40, the question UserQuestionMenu); a player walking in its own conversation who used one
 * ended the conversation on its own client only. They are sites seven and eight (10 Dec).
 *
 * The cancel's entry is hooked; a call from one of those menu opens (told apart by its return address, 9.00 RVAs) is
 * decided from the conversation's owner o (none: slot 1) and this client's slot:
 *   another player's conversation (o != own)  answered 1 without the cancel: the menu opens, the conversation goes on
 *                                               on every client;
 *   this client's own (o == own)                sent: the cancel becomes the owner's CancelConversation, the conversation
 *                                               family's event (op 0x49, as the Lua global's capture), and is answered 1:
 *                                               the menu opens here at once, as in single player, and every client
 *                                               cancels the conversation at the event's agreed step through the stock
 *                                               global (its apply asks the owner rule there). Until 10 Dec it was
 *                                               answered 0: X4 did not open the menu at all while the owner's own
 *                                               conversation ran (a long NPC line held the map, Escape and the interact
 *                                               menu without a word). Refused (answered 0, no menu) only when the event
 *                                               cannot be sent: the family off, the capture not live, the queue full.
 * Every other caller (MD's cancel_conversation, the conversation's own flow, this gate; the other nine player actions
 * with a cancel, which a session refuses: lockstep_ui_compslot.h has no row for their classes) is X4's own.
 * Pinned (the entry's bytes, and each site a call of it); else off and the status says so. Status cancel=installed/kept/
 * refused/passed/sent: kept = another player's left running, refused = the owner's that could not be sent, passed = X4's
 * own callers, sent = the owner's sent to every client.
 *
 * Input actions (12 Dec, the owner's game on 0.26.5.7-rc2, step 42239): the conversation manager's own InputMapping
 * handler (0x1177440, registered for three ids) ends or moves the conversation of now on the pressing client alone:
 * INPUT_ACTION_DIALOG_BACK (0x67) selects the back option (0x11799c0, which raises dialogOptionSelected, or cancels when
 * there is none: a tail jump to the entry), INPUT_ACTION_DIALOG_CLOSE (0x68) cancels (a tail jump to the entry), and
 * INPUT_ACTION_DIALOG_SKIPLINE (0x178) cuts the line and goes on. Their ids are presentation ids, run where pressed (the
 * slot 4 dispatch, lockstep_pilot_stock.h pstk_local_run), and the tail jumps leave our dispatch as the entry's return
 * address: no site, so X4's own. Player 1 closed a menu (WIDGET_BACK) and pressed again (DIALOG_BACK) while player 2's
 * story conversation waited for player 2's choice: the back key cancelled it on player 1's client only, and the
 * conversation's finished cues ran there alone. Two parts now:
 *   the key     the dispatch asks cvc_dialog_key before X4's handler runs for one of the three ids while a conversation
 *               is current: another player's conversation is kept (the handler does not run); this client's own is sent
 *               as the owner's event (DIALOG_CLOSE as CancelConversation, DIALOG_BACK as SelectBackOption, DIALOG_SKIPLINE
 *               as its own number, UIMIS_C_SKIPLINE, whose apply runs X4's handler with the id: cvc_skipline_apply), and
 *               every client does it at the event's agreed step; refused when it cannot be sent.
 *   the class   the entry's rule holds for every call made in one of this client's local phases (uirep_capture_now: the
 *               UI's slot 6, the slot 4 dispatch of presentation ids, an open presentation scope, the render's slot; not
 *               while the replay applies; in the probe's own frame only that dispatch, which drains the scripted keys),
 *               whatever the caller: the menu sites above, a
 *               handler's tail jump, any other UI path. So no local path of a client ends another player's conversation,
 *               and one's own cancel always goes as the owner's event. Simulation callers (MD, the manager's own flow,
 *               the replay's applies) are outside those phases and pass as before.
 * Status cancel_by=<the eight sites>/<local phases: dispatch, ui, presentation, render> and dialog=<back>,<close>,<skip>
 * each kept/sent/refused/passed (passed = no conversation current, or not a session: X4's handler ran). */
#define CVC_ENTRY 0x1179b10u
#define CVC_HEAD 6u
#define CVC_SITES 8u
#define CVC_STUB 0x00u          /* on the page: mov rax,cvc_cancel; jmp rax */
#define CVC_TRAMPOLINE 0x20u    /* the entry's first two instructions, then on at +6 */
static const unsigned cvc_sites[CVC_SITES]={
    0x2d4863u,   /* Lua OpenMenu (0x2d46a0), the keep argument false */
    0x8c8593u,   /* 0x8c8550 (open a menu by name, the menu helper's own keep argument false) */
    0x8c86eeu,0x8c88afu,0x8c8c55u,    /* 0x8c85f0, the menu by name's own branches */
    0xaf3f3du,   /* 0xaf3f20, the interact menu's open */
    0x35d705u,   /* U::ActivateTransporterRoomAction's execute (0x35d5c0): the transporter menu */
    0x362c90u};  /* U::HackPanelAction's execute (0x362b40): the hack's question */
static const unsigned char cvc_head[CVC_HEAD]={0x40,0x53,0x48,0x83,0xec,0x30};   /* push rbx; sub rsp,0x30 */
typedef unsigned char (*cvc_fn)(void *manager,unsigned char force);
static unsigned char *cvc_page;
static unsigned char cvc_patched[5];
static int cvc_installed;
static const char *cvc_why="off";
static cvc_fn cvc_original_test;   /* tests: in place of the trampoline */
static volatile LONG64 cvc_kept,cvc_refused,cvc_passed,cvc_sent;
#define CVC_PHASES 4u   /* the local phases: the slot 4 dispatch, the UI's slot 6, a presentation scope, the render's slot */
static volatile LONG64 cvc_site_hits[CVC_SITES],cvc_phase_hits[CVC_PHASES];
static int view_cas_bytes(unsigned rva,const unsigned char *expected,const unsigned char *value,unsigned n);   /* lockstep_view_points.h */
/* The site index of a return address, -1 none. */
static int cvc_site_of(uintptr_t ret_rva) {
    for(unsigned i=0;i<CVC_SITES;i++) if(ret_rva==cvc_sites[i]) return (int)i;
    return -1;
}
/* The local phase this call runs in (0 dispatch, 1 UI, 2 presentation, 3 render), -1 none: the UI replay's capture rule;
 * in the probe's own frame only the dispatch of this client's presentation ids (its scripted keys, pstk_local_drain, are
 * a person's keys). */
static int cvc_phase(void) {
    if(!uirep_capture_now()) return -1;
    if(uirep_dispatch_depth>0) return 0;
    if(InterlockedCompareExchange(&rid_probe_frame,0,0)) return -1;
    return uirep_ui_depth>0?1:pres_open?2:3;
}
/* 1 another player's conversation (kept), 0 this client's own, from the owner o (none: slot 1) and this client's slot. */
static int cvc_owner_rule(void) {
    const unsigned owner=cvo_owner_now()?cvo_owner_now():1u,own=stats.slot?stats.slot:1u;
    return owner!=own;
}
/* 1 a menu open or a local call that keeps another player's conversation, 0 this client's own (sent), -1 X4's own call. */
static int cvc_rule(uintptr_t ret_rva) {
    if(!stats.active || GetCurrentThreadId()!=ui_thread) return -1;
    if(cvc_site_of(ret_rva)<0 && cvc_phase()<0) return -1;
    return cvc_owner_rule();
}
/* The owner's own conversation call as its event (lockstep_ui_missions.h: the four conversation globals without
 * components, and UIMIS_C_SKIPLINE, travel as their number and an empty argument list). 1 queued. */
static int cvc_send_kind(unsigned kind) {
    if(!uimis_armed || !(uirep_families&UIREP_FAMILY_CONVERSATION)) return 0;
    const unsigned char data[2]={(unsigned char)kind,0};
    if(!uirep_push(UIMIS_OP_CONVERSATION,data,sizeof(data))) return 0;
    if(kind<UIMIS_CONV_KINDS) InterlockedIncrement64(&uimis_conv_captured[kind]);
    uimis_note(UIMIS_OP_CONVERSATION,kind,0);
    return 1;
}
static int cvc_send(void) {return cvc_send_kind(UIMIS_C_CANCEL);}
static unsigned char cvc_dispatch(uintptr_t ret_rva,void *manager,unsigned char force) {
    const int rule=cvc_rule(ret_rva);
    if(rule>=0) {
        const int site=cvc_site_of(ret_rva),phase=site<0?cvc_phase():-1;
        if(site>=0) InterlockedIncrement64(&cvc_site_hits[site]);else if(phase>=0) InterlockedIncrement64(&cvc_phase_hits[phase]);
    }
    if(rule==1) {InterlockedIncrement64(&cvc_kept);return 1;}
    if(rule==0) {
        if(cvc_send()) {InterlockedIncrement64(&cvc_sent);return 1;}
        InterlockedIncrement64(&cvc_refused);return 0;
    }
    InterlockedIncrement64(&cvc_passed);
    return (cvc_original_test?cvc_original_test:(cvc_fn)(void *)(cvc_page+CVC_TRAMPOLINE))(manager,force);
}
__attribute__((noinline)) static unsigned char cvc_cancel(void *manager,unsigned char force) {
    return cvc_dispatch(X4RB(image,(uintptr_t)__builtin_return_address(0)),manager,force);
}
/* ---- the conversation manager's input handler (the key part above) ---- */
#define CVC_DIALOG 0x1177440u          /* its InputMapping handler: (id) */
#define CVC_DIALOG_SIZE 330u
#define CVC_DIALOG_SHA "93858a0dd74cc5a5a43406d9e143d4edfd03a2e09dd36d3b4c9f095a7e3f775f"
#define CVC_ID_BACK 0x67               /* INPUT_ACTION_DIALOG_BACK */
#define CVC_ID_CLOSE 0x68              /* INPUT_ACTION_DIALOG_CLOSE */
#define CVC_ID_SKIPLINE 0x178          /* INPUT_ACTION_DIALOG_SKIPLINE */
enum {CVC_D_BACK,CVC_D_CLOSE,CVC_D_SKIP,CVC_DIALOG_KEYS};
enum {CVC_O_KEPT,CVC_O_SENT,CVC_O_REFUSED,CVC_O_PASSED,CVC_OUTCOMES};
static const unsigned cvc_dialog_kinds[CVC_DIALOG_KEYS]={UIMIS_C_BACK,UIMIS_C_CANCEL,UIMIS_C_SKIPLINE};
static volatile LONG64 cvc_dialog[CVC_DIALOG_KEYS][CVC_OUTCOMES],cvc_skip_applied,cvc_skip_refused;
static void *cvc_dialog_ptr;           /* X4's handler once pinned (tests: their stand-in) */
static int (*cvc_conv_current_test)(void);   /* tests: in place of the manager's current conversation */
static void cvc_counts_reset(void) {
    memset((void *)cvc_site_hits,0,sizeof(cvc_site_hits));memset((void *)cvc_phase_hits,0,sizeof(cvc_phase_hits));
    memset((void *)cvc_dialog,0,sizeof(cvc_dialog));cvc_skip_applied=cvc_skip_refused=0;
}
static int cvc_dialog_index(int id) {return id==CVC_ID_BACK?CVC_D_BACK:id==CVC_ID_CLOSE?CVC_D_CLOSE:id==CVC_ID_SKIPLINE?CVC_D_SKIP:-1;}
static int cvc_conv_current(void) {
    if(cvc_conv_current_test) return cvc_conv_current_test();
    int state=-1,current=0;
    return uimis_conv_state(&state,&current) && current;
}
/* Asked by the slot 4 dispatch (lockstep_pilot_stock.h pstk_call) before an action handler runs. 1: decided here, X4's
 * handler does not run; 0: it runs. */
static int cvc_dialog_key(const void *handler,int id) {
    const int k=cvc_dialog_index(id);
    if(k<0 || !handler || handler!=cvc_dialog_ptr || !cvo_armed || !stats.active || GetCurrentThreadId()!=ui_thread || cvc_phase()<0) return 0;
    if(!cvc_conv_current()) {InterlockedIncrement64(&cvc_dialog[k][CVC_O_PASSED]);return 0;}   /* nothing to end or move */
    if(cvc_owner_rule()) {InterlockedIncrement64(&cvc_dialog[k][CVC_O_KEPT]);return 1;}
    InterlockedIncrement64(&cvc_dialog[k][cvc_send_kind(cvc_dialog_kinds[k])?CVC_O_SENT:CVC_O_REFUSED]);
    return 1;
}
/* The apply of the owner's UIMIS_C_SKIPLINE (every client, the replay's frame, the owner's may already asked by the Lua
 * core): X4's handler with the skip id, as the owner's key did in single player. 1 ran, 0 refused (not pinned, no
 * conversation: the same on every client). */
static int cvc_skipline_apply(void) {
    if(!cvc_dialog_ptr || !cvc_conv_current()) {InterlockedIncrement64(&cvc_skip_refused);return 0;}
    ((void(*)(int))cvc_dialog_ptr)(CVC_ID_SKIPLINE);
    InterlockedIncrement64(&cvc_skip_applied);return 1;
}
/* " cancel_by=s0/../s7/d/u/p/r dialog=k/s/r/p,k/s/r/p,k/s/r/p skip=applied/refused" ("dialog=-": the handler not pinned). */
static int cvc_status_more(char *out,size_t cap) {
    int n=snprintf(out,cap," cancel_by=");
    for(unsigned i=0;i<CVC_SITES && n>0 && (size_t)n<cap;i++) n+=snprintf(out+n,cap-(size_t)n,"%lld/",(long long)cvc_site_hits[i]);
    for(unsigned i=0;i<CVC_PHASES && n>0 && (size_t)n<cap;i++) n+=snprintf(out+n,cap-(size_t)n,i+1<CVC_PHASES?"%lld/":"%lld",(long long)cvc_phase_hits[i]);
    if(n>0 && (size_t)n<cap) n+=snprintf(out+n,cap-(size_t)n," dialog=");
    if(n>0 && (size_t)n<cap && !cvc_dialog_ptr) n+=snprintf(out+n,cap-(size_t)n,"-");
    else for(unsigned k=0;k<CVC_DIALOG_KEYS && n>0 && (size_t)n<cap;k++)
        n+=snprintf(out+n,cap-(size_t)n,"%s%lld/%lld/%lld/%lld",k?",":"",(long long)cvc_dialog[k][CVC_O_KEPT],(long long)cvc_dialog[k][CVC_O_SENT],
                    (long long)cvc_dialog[k][CVC_O_REFUSED],(long long)cvc_dialog[k][CVC_O_PASSED]);
    if(n>0 && (size_t)n<cap) n+=snprintf(out+n,cap-(size_t)n," skip=%lld/%lld",(long long)cvc_skip_applied,(long long)cvc_skip_refused);
    return n>0 && (size_t)n<cap?n:0;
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
    cvc_kept=cvc_refused=cvc_passed=cvc_sent=0;cvc_counts_reset();
    if(!view_cas_bytes(CVC_ENTRY,cvc_head,cvc_patched,5)) {cvc_why="entry";return 0;}
    cvc_dialog_ptr=hash_ok(X4P(CVC_DIALOG),CVC_DIALOG_SIZE,CVC_DIALOG_SHA)?(void *)X4P(CVC_DIALOG):NULL;   /* absent: dialog=- */
    cvc_installed=1;cvc_why="-";return 1;
}
static void cvc_restore(void) {
    cvc_dialog_ptr=NULL;
    if(cvc_installed && view_cas_bytes(CVC_ENTRY,cvc_patched,cvc_head,5)) {cvc_installed=0;cvc_why="off";}
    else if(cvc_installed) cvc_why="restore";
}
/* 1 while the entry is ours (or the guard is off). */
static int cvc_intact(void) {return !cvc_installed || !memcmp(X4P(CVC_ENTRY),cvc_patched,5);}
