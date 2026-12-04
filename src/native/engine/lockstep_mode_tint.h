/* A player 2..N's own mode tint (3 Dec, the 0.25.1 two-PC game: "the orange UI effect doesn't appear for player 2 when
 * they engage travel mode"). Presentation only, this client's own screen; no stop reason.
 *
 * X4 tints the cockpit while the player's travel drive, long-range scan or scan mode is on: md/modes.xml's Modes.Start
 * runs set_cockpit_tint with libraries/colors.xml's playeractivity_travel (orange_dark_glow, the "orange UI effect"),
 * playeractivity_longrangescan (cyan_bright_glow) or playeractivity_scan (magenta_dark_glow) and, at the mode's end,
 * set_cockpit_tint resettodefault sethudcolors. Those cues hear 'startactivity' on player 1's object only, and the session
 * keeps their frames slot 1's (lockstep_mission_owners.h, Modes among the notice scripts: shown on client 1 only). A player
 * 2..N's modes are set by the UI replay's adapter without MD (lockstep_ui_replay.h): its client heard its mode sounds
 * (native_gate_ui_replay_core.lua S.mode_sounds, 1 Dec) but its cockpit was never tinted.
 *
 * What the action does [F, X4.exe 9.00, Scripts::SetCockpitTintAction's execute 0xc08b80, pinned whole]: the tint is a
 * set of globals the cockpit's drawing reads: the colour as four floats at 0x6adfb40 (red, green, blue from the colour's
 * bytes times 1/255, 0), the frequency 0x6adfb50, the end frequency 0x6adfb54, the amplitude 0x6adfb58, the duration
 * 0x6adfb60 (-1 none) and its start 0x6adfb68. A named colour comes from the colour map [0x6cf1588] (colour-blind modes
 * applied: 0x1238c20(map, &argb) is that transform for a colour given by bytes, the action's r/g/b form); sethudcolors
 * calls the HUD's colour object ([[0x6cf1520]+0x3b8]) slot 0x340 (r, g, b) or, at the reset, slot 0x348.
 *
 * Here gate.mode_tint(activity) does the same on this client for its own slot's mode, called by the probe when the
 * receipt shows its own slot's activity change (S.mode_sounds, the same moment its mode sound plays): 1/2/3 the mode's
 * colour (colors.xml's bytes of 9.00 through X4's colour-blind transform), steady (frequency and amplitude 0: the pulse md
 * plays while the travel drive charges is left out); 0 X4's reset with the HUD's colours back. Only on a client whose own
 * slot is 2..N (client 1's player has md/modes.xml); nothing of it reaches the simulation. gate.mode_tint_look() reads the
 * tint as the cockpit sees it (tests: player 2's screen tinted, player 1's not). Status in the look. */
#define MTINT_ACTION 0xc08b80u
#define MTINT_ACTION_SIZE 0x444u
#define MTINT_ACTION_SHA "08168a66b01065031faffa57681e349cda3be67556745167a76160c111dab2d9"
#define MTINT_TRANSFORM 0x1238c20u        /* (colour map, &argb): the colour-blind transform, in place */
#define MTINT_TRANSFORM_SIZE 0x2bcu
#define MTINT_TRANSFORM_SHA "5ee8b7809045fce54da6ee3e42ba15e3cb4c13481689ef74609ed67d5b7b9ca2"
#define MTINT_COLOUR 0x6adfb40u           /* four floats */
#define MTINT_FREQUENCY 0x6adfb50u        /* float */
#define MTINT_END_FREQUENCY 0x6adfb54u    /* float */
#define MTINT_AMPLITUDE 0x6adfb58u        /* float */
#define MTINT_DURATION 0x6adfb60u         /* double, -1 none */
#define MTINT_UI 0x6cf1520u               /* +0x3b8 -> -> the HUD's colour object */
#define MTINT_UI_HUD 0x3b8u
#define MTINT_HUD_SET 0x340u
#define MTINT_HUD_RESET 0x348u
#define MTINT_COLOURS 0x6cf1588u          /* the colour map */
#define MTINT_MODES 4u
static const uint32_t mtint_argb[MTINT_MODES]={0u,0xffb36100u,0xff4dfcffu,0xffb300b3u};   /* none, travel, long-range scan, scan */
static int mtint_checked,mtint_ok;
static int mtint_last=-1;
static volatile LONG64 mtint_sets,mtint_resets,mtint_refused;
static const char *mtint_why="-";
static int (*mtint_own_slot_test)(void);   /* tests: this client's own slot */
static int mtint_pins(void) {
    if(!mtint_checked) {
        mtint_checked=1;
        mtint_ok=image && hash_ok(X4P(MTINT_ACTION),MTINT_ACTION_SIZE,MTINT_ACTION_SHA) &&
            hash_ok(X4P(MTINT_TRANSFORM),MTINT_TRANSFORM_SIZE,MTINT_TRANSFORM_SHA);
        if(!mtint_ok) mtint_why="pins";
    }
    return mtint_ok;
}
static void *mtint_hud(void) {
    unsigned char *ui=NULL,*cell=NULL;void *hud=NULL;
    if(!read_local(X4P(MTINT_UI),&ui,8) || !ui || !read_local(ui+MTINT_UI_HUD,&cell,8) || !cell || !read_local(cell,&hud,8)) return NULL;
    return hud;
}
/* 1 done. The mode's colour (1..3) or X4's reset (0); this client's own slot only, the frame thread only. */
static int mtint_apply(int activity) {
    const int own=mtint_own_slot_test?mtint_own_slot_test():(int)stats.slot;
    if(activity<0 || activity>=(int)MTINT_MODES || own<2 || own>(int)PILOT_SLOTS || GetCurrentThreadId()!=ui_thread) {
        InterlockedIncrement64(&mtint_refused);mtint_why="refused";return 0;
    }
    if(!mtint_pins()) {InterlockedIncrement64(&mtint_refused);return 0;}
    void *hud=mtint_hud();
    __try {
        if(!activity) {   /* set_cockpit_tint resettodefault sethudcolors */
            const float zero[4]={0,0,0,0};const double none=-1.0;const float f0=0.0f;
            memcpy(X4P(MTINT_COLOUR),zero,16);memcpy(X4P(MTINT_FREQUENCY),&f0,4);memcpy(X4P(MTINT_END_FREQUENCY),&f0,4);
            memcpy(X4P(MTINT_AMPLITUDE),&f0,4);memcpy(X4P(MTINT_DURATION),&none,8);
            if(hud) ((void(*)(void*))(*(void***)hud)[MTINT_HUD_RESET/8])(hud);
            InterlockedIncrement64(&mtint_resets);
        } else {          /* set_cockpit_tint color=..., frequency 0, amplitude 0, no duration */
            uint32_t argb=mtint_argb[activity];void *map=NULL;
            if(read_local(X4P(MTINT_COLOURS),&map,8) && map) ((void(*)(void*,uint32_t*))(void*)X4P(MTINT_TRANSFORM))(map,&argb);
            const float scale=1.0f/255.0f;
            const float colour[4]={(float)((argb>>16)&0xffu)*scale,(float)((argb>>8)&0xffu)*scale,(float)(argb&0xffu)*scale,0.0f};
            const double none=-1.0;const float f0=0.0f;
            memcpy(X4P(MTINT_COLOUR),colour,16);memcpy(X4P(MTINT_FREQUENCY),&f0,4);memcpy(X4P(MTINT_END_FREQUENCY),&f0,4);
            memcpy(X4P(MTINT_AMPLITUDE),&f0,4);memcpy(X4P(MTINT_DURATION),&none,8);
            InterlockedIncrement64(&mtint_sets);
        }
    }
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {
        mtint_ok=0;mtint_why="fault";InterlockedIncrement64(&mtint_refused);return 0;
    }
    mtint_last=activity;mtint_why="-";return 1;
}
/* The tint as the cockpit reads it: colour, frequency, amplitude, duration; then this module's counts. */
static int mtint_look(char *out,size_t capacity) {
    float colour[4]={0,0,0,0},frequency=0,amplitude=0;double duration=0;
    if(image) {
        read_local(X4P(MTINT_COLOUR),colour,16);read_local(X4P(MTINT_FREQUENCY),&frequency,4);
        read_local(X4P(MTINT_AMPLITUDE),&amplitude,4);read_local(X4P(MTINT_DURATION),&duration,8);
    }
    const int tinted=colour[0]!=0.0f || colour[1]!=0.0f || colour[2]!=0.0f;
    int n=snprintf(out,capacity,"tint=%d rgb=%.3f/%.3f/%.3f frequency=%.2f amplitude=%.2f duration=%.2f own_tint=%d/%lld/%lld/%lld last=%d why=%s",
                   tinted,colour[0],colour[1],colour[2],frequency,amplitude,duration,mtint_ok,(long long)mtint_sets,(long long)mtint_resets,
                   (long long)mtint_refused,mtint_last,mtint_why);
    return n>0 && (size_t)n<capacity?n:0;
}
