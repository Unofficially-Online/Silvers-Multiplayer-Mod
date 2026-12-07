/* A player leaves (7 Dec; the user's X4, player 2, hung about 5 s and crashed after Quit, tick 13,097 of a 2-client game).
 *
 * X4.exe 9.00, read in the binary: the game client [0x6cf1520] holds the running module (the game) at +0x2a0. Quit
 * (QuitGame: 0x121baa0) sets the module's state (+0x70) to 3, Exit to main menu (QuitModule: 0xef38d0) to 2, a load 2 or 3;
 * the next frame's GameClient::Move (0x122b360, on the MoveWorker) ends that module, which tears the world down
 * (0x8d2b80, 0x9ec1d0; 4.5 s in the user's game, X4's own work), and for Quit the frame after that posts WM_CLOSE. So the
 * gate's frame hook runs at least twice more: once with the world still whole, then with it gone. That second one crashed:
 * before any of the gate's checks the music of this client's player (lockstep_local_audio.h laud_frame, players 2..N only)
 * walked from the freed P_k up to a half-destroyed space and called X4's music test on it, a pure virtual call, which X4's
 * crash reporter takes (0xcce17002, no access violation, so no __except of the walk's took it).
 *
 * Here: leave_due, the first thing the frame hook asks. X4 is asked to end the game (the module's state 2 or 3: the world is
 * whole, the MoveWorker parked, the stop is the ordinary one), or the world went already (X4's teardown flag, now or seen
 * by the main thread's frame wait meanwhile, or another g_Universe than the session's: the fallback). The gate then stops
 * (reason 6, as for a closed window) before anything of it touches the world, and X4 ends alone. EXIT_NOTE what=left in the
 * crash note says which (state=, world=).
 *
 * And leave_tell: a gate that stops after its first step never reports again (it starts once per process), so it tells the
 * relay, NGLEAVE|1|<token>|<slot>|<reason>, LEAVE_COPIES times, and the relay drops the slot as soon as the others wait for
 * it, not after --stall-drop-ms (15 s). Sent by finish() (the page's Leave is one of its stops) and
 * by the shutdown's wait after the window went (lockstep_mass_traffic.h mt_quit_wait: no frame hook follows the main
 * loop). A relay of an earlier release ignores it, and so does one that
 * ended the session itself. */
#pragma once
#define LEAVE_STOP_REASON 6u
#define LEAVE_COPIES 3u
#define LEAVE_CLIENT 0x6cf1520u        /* X4::GameClient * */
#define LEAVE_MODULE 0x2a0u            /* the running module */
#define LEAVE_STATE 0x70u              /* the module's state: 2 ended, 3 ended with what comes next named */
#define LEAVE_QUIT_MODULE 0xef38d0u    /* U::QuitModuleAction: the three offsets above, in code */
#define LEAVE_UNIVERSE 0x3d198f8u      /* g_Universe */
/* From LEAVE_QUIT_MODULE+7, after mov rax,[rip+d32]: mov rcx,[rax+0x2a0]; mov al,1; test rcx,rcx; je +7; mov dword [rcx+0x70],2; ret. */
static const unsigned char leave_shape[22]={0x48,0x8b,0x88,0xa0,0x02,0x00,0x00,0xb0,0x01,0x48,0x85,0xc9,0x74,0x07,0xc7,0x41,0x70,0x02,0x00,0x00,0x00,0xc3};
static int leave_pin;                  /* 0 not looked yet, 1 X4's code is the expected one, -1 it is not: the fallback alone */
static volatile LONG leave_went,leave_told;
static void *leave_universe;           /* g_Universe at the session's first frames */
static int gate_wire_send(const char *data,size_t n);
static int gate_wire_sealed(void);     /* lockstep_wire_crypto_gate.h: sealed datagrams, one thread's */
static int leave_playing(void) {return stats.active && stats.issued && image && !(boot_mode && boot_phase<3);}
static int leave_pinned(void) {
    if(!leave_pin) {
        unsigned char now[7+sizeof(leave_shape)];int32_t d=0;
        leave_pin=-1;
        if(read_local(X4P(LEAVE_QUIT_MODULE),now,sizeof(now)) && !memcmp(now,"\x48\x8b\x05",3) && !memcmp(now+7,leave_shape,sizeof(leave_shape))) {
            memcpy(&d,now+3,4);
            if(d==X4D(LEAVE_CLIENT,LEAVE_QUIT_MODULE+7u)) leave_pin=1;
        }
    }
    return leave_pin>0;
}
/* The running module's state, 0 when it cannot be read. */
static unsigned leave_state(void) {
    unsigned char *client=NULL,*module=NULL;uint32_t state=0;
    if(!leave_pinned() || !read_local(X4P(LEAVE_CLIENT),&client,8) || !client || !read_local(client+LEAVE_MODULE,&module,8) || !module ||
       !read_local(module+LEAVE_STATE,&state,4)) return 0;
    return state;
}
/* The main thread's frame wait (lockstep_render_midstep.h rmid_wait): X4's teardown flag is down again when the frame ends. */
static void leave_watch(void) {if(!leave_went && leave_playing() && mt_world_going()) InterlockedExchange(&leave_went,1);}
/* The frame hook, first: 1 X4 ends the game, or has ended it. */
static int leave_due(void) {
    if(!leave_playing()) return 0;
    void *universe=NULL;
    if(!read_local(X4P(LEAVE_UNIVERSE),&universe,8)) universe=leave_universe;
    if(!leave_universe) leave_universe=universe;
    const int gone=leave_went || mt_world_going() || universe!=leave_universe;
    const unsigned state=leave_state();
    if(!gone && state!=2u && state!=3u) return 0;
    InterlockedExchange(&crash_note_left,1);
    char line[160];
    const int n=snprintf(line,sizeof(line),"[X4LAN] NATIVE_GATE EXIT_NOTE what=left tick=%llu state=%u world=%s\r\n",
                         (unsigned long long)stats.issued,state,gone?"gone":"whole");
    if(n>0 && (size_t)n<sizeof(line)) crash_note_write(line,n);
    return 1;
}
/* finish() (any thread, the gate still active) and the shutdown's wait (main thread): once per process. */
static void leave_tell(unsigned reason) {
    if(!leave_playing() || portable_wire_enabled || gd_enabled || wire_version<3 || connection==INVALID_SOCKET) return;
    if(gate_wire_sealed() && GetCurrentThreadId()!=main_thread) return;   /* the seal's counter is the main thread's */
    if(InterlockedExchange(&leave_told,1)) return;
    char text[96];const int n=snprintf(text,sizeof(text),"NGLEAVE|1|%s|%u|%u",secret,stats.slot,reason);
    if(n<=0 || (size_t)n>=sizeof(text)) return;
    for(unsigned i=0;i<LEAVE_COPIES;i++) gate_wire_send(text,(size_t)n);
}
