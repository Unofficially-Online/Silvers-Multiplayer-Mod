/* The map and the fullscreen menus in every drawn frame (native_gate_ui_frames, a session default; 'observe' measures
 * only; Windows gate; presentation only, client local; stop reason 244). docs/PIPELINING.md "The UI between the steps".
 *
 * The user (1 Dec, 0.24): about 60 frames a second with the midstep frame, but the map's camera, its drag and its zoom
 * moved at the step rate (about 29 Hz, uneven when steps are busy). Measured: 28.9 steps a second with the map open, about
 * 60 frames shown, the draw cost unchanged: the map and menus took their state once a step.
 *
 * What X4 does (9.00, read in the binary):
 *  - The map is a U::HoloMap (vtable 0x2c2cee0), a scene AddHoloMap 0x22c270 hangs into the player's room: the world tree
 *    moves it in slot 3 (UniverseFrameUpdate 0x9fdef0 -> [Universe+0x228] slot 674 -> Component/Positional::Move ->
 *    HoloMap slot 674 0xe18f30). That Move takes its own time step from X4's real time (0x6b60e40, which FrameTick advances
 *    by the fixed step: nothing between two steps) against holomap+0x2c8, at most 1 s, nothing under 1e-4 s: the pan from
 *    the cursor (0xe1d030: the cursor 0xe1c840 against the grab point +0x350, every frame), the map keys and the zoom target
 *    (0xe1d810), the focus, the camera's damped approach to its targets (0xe1e230: centre +0x320 to +0x330, rotation +0x360
 *    to +0x390, distance +0x3dc), the behaviour's frame (slot 12), then Positional::Move of its children. StartPanMap,
 *    StopPanMap, ZoomMap (the Lua's mouse and wheel events) only set the grab point and the targets.
 *  - The map's camera (U::HoloMapCameraMovementController 0x2c3fba0, controller+0x90 its holomap; slot 49 0xda25a0 reads
 *    the centre, rotation and distance) is in the universe's camera list (+0x2c0, count +0x3c0): its view bank is refilled
 *    in slot 3 (0x9fe573 -> 0x979ce0 -> 0x9799f0 into the write bank, made the read bank by the swap at 0x9fe5a4) and drawn
 *    by slot 10 from the read bank (camera+0x30+R*0x2b0, R = *0x38f4ee0 on the MoveWorker, lockstep_render_display.h).
 *  - The cursor X4 reads (XIn::Mouse, input+0x64a8: x +0x248, y +0x24c) is written by X4's window procedure 0x12aea30 on the
 *    main thread at each mouse message: it is current in every frame. Buttons and the wheel become events in slot 4
 *    (XIn::Base::Move 0xdcc80) that the UI takes in slot 6 (UI::CUIController::Move 0xb3bad0: the message pump 0xae9880,
 *    then CXAnarkController::Move, every Lua onUpdate).
 * The midstep frame and the render-only frames run slot 10 only (lockstep_render_frames.h, lockstep_render_midstep.h), so
 * between two steps the map's camera stood still and no menu updated.
 *
 * Here, in an extra frame (rf_frame_open: a render-only frame or the midstep), on the MoveWorker at the entry of slot 10's
 * wrapper (render_rng_move, before render_rng_execute: the camera pre-pass done, no display swap in place yet), with the
 * thread's word on the render stream (render_rng_state, as slot 10's draws) and only while a fullscreen menu is displayed
 * (0x8cd710, X4's own test; the map is one) or a map camera is listed:
 *   1. the map: for every listed camera whose controller is a HoloMapCameraMovementController with a U::HoloMap, X4's own
 *      slot 674 of that holomap, run to the frame's display time instead of X4's step-quantized real time: the time it was
 *      last brought to (+0x2c8) is set so that its step is the frame's share (base + s T less that time; base the real
 *      time of the step the frame follows, s the frame's display offset: rmid_s, or the render-only frames' 'gap' clock,
 *      T one step), and afterwards to the frame's time, so the next Move (an extra frame's or the step's own slot 3) goes on
 *      from there: every step still adds up to one step of the map's motion. In this client's view scope (rid_scope: what it
 *      makes takes local runtime IDs, what it asks of the attention model is the view's, lockstep_view_points.h). Then that
 *      camera's view bank refilled by X4's 0x9799f0 into the READ bank, which this frame's slot 10 draws (the next step's
 *      slot 3 refills the other bank and swaps as ever). A fault in the holomap's Move turns the map part off (why=).
 *   2. the UI (only while a fullscreen menu is displayed): slot 6's own entry (g_VbiTable[6], CUIController+8: vtable 0x2bc07d0 slot 1, through the gate's wrappers:
 *      pres_ui_move with the presentation scope on clients 2..N and own-predict's HUD scope, the UI replay's depth), with
 *      uif_extra set: the gate's probe answers gate.ui_frames_extra() == 1 and its onUpdate does the chat's presentation
 *      only, never its per-step frame (records, captures, census, digest, every per-tick module). Everything else in slot 6
 *      is what a step's slot 6 runs, and its guards are per call, not per tick: a world-changing call in a local phase is
 *      captured into the queue the next step's probe frame takes (uirep_take stamps the tick it takes them in) or refused
 *      (ui_guard); UI allocations take the ui list (the UI move's body on the stack); evaluations are blocked (view_ui
 *      slot 6); the UI's lazy container queries are blocked (ui_lazy: Lua or the map's display sites on the stack); UI
 *      holds never reach the traffic network (ui_holds); the HUD zone and gate-transit passes are presentation.
 * The budget (live 2 Dec, the map open at 150 ms: its Lua made the UI pass 6.5 ms): in a midstep the pass is the step's own
 * MoveWorker time, so it runs there only when the last step's own busy time (rmid_busy_us), the midstep's slot 10
 * (rf_slot10_r_us), the pass's measured cost (a moving mean) and UIF_UI_MARGIN_US fit one tick and the steps are not
 * behind (the midstep's own rule); otherwise the midstep does the map's part only (13 us: the map's camera still moves in
 * that frame) and counts skips=budget. A render-only frame runs in the step's idle time: always (its planner measures it).
 * Not run: slot 4 (the input dispatch: its flight contexts and the stock capture are the step's), slot 3 (the world). So a
 * click, a key or a wheel step still reaches the UI at the next step (at most one step later than X4 would), while what
 * follows the cursor (the drag, the hover, a slider) and what a step only starts (the zoom's and the pan's approach, the
 * menus' animations on X4's wall-clock time) move in every frame. The map's icons keep the step's view caches (BuildCache
 * runs in slot 3 only): they sit where the world is, the camera moves over them.
 *
 * Measured in every slot 10 call (also with 'observe', the A/B's other side): the first map camera's drawn bank entry
 * against the last drawn one (map=frames per kind step/render/mid, moved= frames whose map picture changed), the age of
 * the map's picture at its draw (age_us: now less the update it shows: this step's slot 3 for a step frame and for an
 * extra frame without the pass, the pass's refill otherwise), the UI updates (menu_steps: step frames with a fullscreen
 * menu, passes: extra-frame UI passes) and, per status window, the rates per second (map_fps_x10, ui_fps_x10).
 * Pins (at the first frame; a mismatch leaves the module off, why=pins): 0x8cd710, the holomap's Move 0xe18f30 and its
 * vtable slot 674, the refill 0x9799f0. Status UI_FRAMES (gate.ui_frames_status). */
#define UIF_STOP_REASON 244u
#define UIF_MENU_SHOWN 0x8cd710u           /* is any fullscreen menu displayed (a leaf: the menus' tree at 0x2f611c0, +0x40) */
#define UIF_MENU_SHOWN_SIZE 0x6au
#define UIF_MENU_SHOWN_SHA "16fc44abcc941c971102c8a4ca5d4a36025f763a099bcf3071bd26d27b19a1da"
#define UIF_HOLOMAP_MOVE 0xe18f30u         /* U::HoloMap slot 674 (its Move) */
#define UIF_HOLOMAP_MOVE_SIZE 0x23fu
#define UIF_HOLOMAP_MOVE_SHA "7503a0910b75c84aa18b85fb49257e8a212805205b6907050a90e95c21492fc3"
#define UIF_REFILL 0x9799f0u               /* a camera's view bank refill (camera, bank block) */
#define UIF_REFILL_SIZE 0x2e6u
#define UIF_REFILL_SHA "5f15d5c3f7ab81f3f044910eade398bf4aec1a6acd019490797f985bcb1fd46f"
#define UIF_HOLOMAP_VT 0x2c2cee0u          /* U::HoloMap */
#define UIF_HOLOMAP_SLOT 674u
#define UIF_MAP_CONTROLLER_VT 0x2c3fba0u   /* U::HoloMapCameraMovementController */
#define UIF_UI_VT 0x2bc07d0u               /* UI::CUIController's XVbiHandler vtable (g_VbiTable[6] = CUIController+8) */
#define UIF_UI_SLOT 6u
#define UIF_CONTROLLER 0x20u               /* camera+0x20: its movement controller */
#define UIF_HOLOMAP 0x90u                  /* controller+0x90: the holomap */
#define UIF_BEHAVIOR 0x2c0u                /* holomap+0x2c0: its behaviour (the Move does nothing without one) */
#define UIF_LAST 0x2c8u                    /* holomap+0x2c8: the real time its Move last ran at (double) */
#define UIF_UNIVERSE 0x3d198f8u
#define UIF_CAMERAS 0x2c0u                 /* Universe+0x2c0: the cameras (inline pointers), count +0x3c0 */
#define UIF_CAMERA_COUNT 0x3c0u
#define UIF_CAMERAS_MAX 32u
#define UIF_BANK 0x30u                     /* camera+0x30+bank*0x2b0: its view bank */
#define UIF_BANK_STRIDE 0x2b0u
#define UIF_BANK_ENTRIES 0x10u             /* the entries: inline while the capacity (+0x290) is 8, else +0x10 holds them */
#define UIF_BANK_CAPACITY 0x290u
#define UIF_BANK_COUNT 0x2a0u
#define UIF_BANK_INLINE 8u
#define UIF_ENTRY 0x50u                    /* an entry: key, pad, translation row, three rotation rows */
#define UIF_VIEW_INDEX 0x38f4ee0u          /* the MoveWorker's read bank */
#define UIF_DT_MIN 1e-4                    /* the holomap's own floor: a smaller step does nothing */
#define UIF_DT_MAX 0.5                     /* more than half a second to catch up (a pause, the first frame): the step's own */
#define UIF_IMAGE_SIZE 0x6fa9000u
#define UIF_UI_MARGIN_US 1000u             /* the budget's margin for a UI pass in a midstep */
enum {UIF_OFF,UIF_ON,UIF_OBSERVE};
enum {UIF_STEP,UIF_RENDER,UIF_MID,UIF_KINDS};
typedef unsigned char (*uif_menu_fn)(void);
typedef void (*uif_obj_fn)(void *);
typedef uint64_t (*uif_refill_fn)(void *,void *);
/* X4's functions (resolved at the first frame; the tests put their own in). */
static struct {uif_menu_fn menu_shown;uif_obj_fn holomap_move;uif_refill_fn refill;} uif_fn;
static int uif_mode,uif_pins_checked,uif_map_off;
static volatile LONG uif_extra;                       /* inside an extra frame's UI pass (gate.ui_frames_extra) */
static const char *uif_stage="off",*uif_why="-";
static char uif_why_text[48];
static uint64_t uif_frames,uif_passes,uif_skip_menu,uif_skip_join,uif_skip_ui,uif_skip_state,uif_ui_calls,uif_ui_us_sum,uif_ui_us_max;
static uint64_t uif_skip_budget,uif_ui_est_us,uif_mid_ui,uif_render_ui;
static uint64_t uif_maps,uif_map_skips,uif_refills,uif_map_faults,uif_map_us_sum,uif_rng_steps,uif_rng_unknown,uif_menu_steps,uif_nested;
static uint64_t uif_map_frames[UIF_KINDS],uif_map_moved[UIF_KINDS],uif_age_sum_us[UIF_KINDS],uif_age_max_us[UIF_KINDS];
static uint64_t uif_win_frames,uif_win_moved,uif_win_ui,uif_win_age_sum_us;
static int64_t uif_win_start,uif_step_at,uif_map_at;
static double uif_s_last;
static unsigned char *uif_seen_camera;
static unsigned char uif_seen_entry[UIF_ENTRY];
static int uif_seen_valid;
static int uif_fail(const char *why) {if(!strcmp(uif_why,"-")) uif_why=why;uif_stage="failed";return 0;}
static uint32_t uif_vt(const unsigned char *object) {
    uintptr_t vt=0;
    if(!object || !image || !sample_read(object,&vt,8) || vt<(uintptr_t)image || X4R(vt)>=UIF_IMAGE_SIZE) return 0;
    return (uint32_t)(X4R(vt));
}
static int uif_pins(void) {
    if(!uif_pins_checked) {
        void *slot=NULL;
        int ok=image && hash_ok(X4P(UIF_MENU_SHOWN),UIF_MENU_SHOWN_SIZE,UIF_MENU_SHOWN_SHA) &&
               hash_ok(X4P(UIF_HOLOMAP_MOVE),UIF_HOLOMAP_MOVE_SIZE,UIF_HOLOMAP_MOVE_SHA) && hash_ok(X4P(UIF_REFILL),UIF_REFILL_SIZE,UIF_REFILL_SHA) &&
               sample_read(X4P(UIF_HOLOMAP_VT)+8u*UIF_HOLOMAP_SLOT,&slot,8) && slot==(void*)(X4P(UIF_HOLOMAP_MOVE));
        if(ok && !uif_fn.menu_shown) {
            uif_fn.menu_shown=(uif_menu_fn)(void*)(X4P(UIF_MENU_SHOWN));uif_fn.holomap_move=(uif_obj_fn)(void*)(X4P(UIF_HOLOMAP_MOVE));
            uif_fn.refill=(uif_refill_fn)(void*)(X4P(UIF_REFILL));
        }
        uif_pins_checked=ok?1:-1;
        if(!ok) uif_fail("pins");
    }
    return uif_pins_checked==1;
}
/* gate.ui_frames(mode): before the start, with the render-only frames; afterwards the same value only. */
static int uif_configure(int mode,int started) {
    if(mode!=UIF_OFF && mode!=UIF_ON && mode!=UIF_OBSERVE) return 0;
    if(started) return uif_mode==mode;
    if(mode && !rf_fps) return 0;
    uif_mode=mode;uif_stage=mode==UIF_ON?"armed":mode==UIF_OBSERVE?"observe":"off";uif_why="-";
    uif_pins_checked=uif_map_off=0;return 1;
}
/* Pure: the holomap's Move brought to the frame's display time. last: the time it was last brought to (+0x2c8), real: X4's
 * real time now, base: the real time of the step the frame follows (the midstep: real less one step), s: the frame's display
 * offset, step: one step (s). 1: *before into +0x2c8 for X4's Move (whose step is then real - before, the frame's share),
 * *after into it afterwards (the next Move counts from the frame's time); 0: nothing to do (or the step's own to do). */
static int uif_virtual(double last,double real,double base,double s,double step,double *before,double *after) {
    if(!(step>0) || !isfinite(last) || !isfinite(real) || !isfinite(base) || !isfinite(s)) return 0;
    if(s<0) s=0;
    if(s>1) s=1;
    const double target=base+s*step,dt=target-last;
    if(!(dt>=UIF_DT_MIN) || dt>UIF_DT_MAX) return 0;
    *before=real-dt;*after=target;return 1;
}
/* Pure: a UI pass fits this midstep: the last step's own busy time, the midstep's slot 10, the pass's estimated cost and the
 * margin inside one tick, and the steps not behind (the midstep's own rule). No tick: 1; no estimate yet: its first pass. */
static int uif_ui_fits(uint64_t busy_us,uint64_t mid_us,uint64_t ui_us,uint64_t tick_us,uint64_t window_mean_us) {
    if(!tick_us) return 1;
    if(window_mean_us && window_mean_us*(100-RMID_BEHIND_PCT)>tick_us*100) return 0;
    return busy_us+mid_us+ui_us+UIF_UI_MARGIN_US<=tick_us;
}
/* The listed cameras that show a holomap (the map's and every menu's own; the radar's controller is another class). */
static unsigned uif_map_cameras(unsigned char **cameras,unsigned char **holomaps,unsigned capacity) {
    unsigned char *universe=NULL;uint64_t count=0;unsigned n=0;
    if(!image || !sample_read(X4P(UIF_UNIVERSE),&universe,8) || !universe || !sample_read(universe+UIF_CAMERA_COUNT,&count,8)) return 0;
    if(count>UIF_CAMERAS_MAX) count=UIF_CAMERAS_MAX;
    for(uint64_t i=0;i<count && n<capacity;i++) {
        unsigned char *camera=NULL,*controller=NULL,*holomap=NULL,*behavior=NULL;
        if(!sample_read(universe+UIF_CAMERAS+8u*i,&camera,8) || !camera || !sample_read(camera+UIF_CONTROLLER,&controller,8) ||
           uif_vt(controller)!=UIF_MAP_CONTROLLER_VT || !sample_read(controller+UIF_HOLOMAP,&holomap,8) || uif_vt(holomap)!=UIF_HOLOMAP_VT ||
           !sample_read(holomap+UIF_BEHAVIOR,&behavior,8) || !behavior) continue;
        cameras[n]=camera;holomaps[n]=holomap;++n;
    }
    return n;
}
static unsigned uif_read_bank(void) {unsigned bank=2;return image && sample_read(X4P(UIF_VIEW_INDEX),&bank,4) && bank<=1?bank:2;}
/* The frame's display offset: the midstep's, or the render-only frames' 'gap' clock (lockstep_render_display.h). */
static double uif_offset(int midstep) {return midstep?rmid_s:rdisp_time_offset();}
/* The map part of a pass: every map camera's holomap to the frame's time, its bank refilled into the read bank. */
static void uif_maps_pass(int midstep,unsigned bank) {
    unsigned char *cameras[UIF_CAMERAS_MAX],*holomaps[UIF_CAMERAS_MAX];
    const unsigned n=uif_map_cameras(cameras,holomaps,UIF_CAMERAS_MAX);
    if(!n || uif_map_off || bank>1 || !gate_tick_hz) return;
    const double step=1.0/(double)gate_tick_hz,s=uif_offset(midstep);
    double real=0;memcpy(&real,X4P(REAL_RVA),8);
    const double base=midstep?real-step:real;
    const int64_t t0=rf_qpc();
    uif_s_last=s;
    const DWORD scope=rid_scope_thread;rid_scope(1);
    __try {   /* the view scope back also when an exception of X4's unwinds through here */
    for(unsigned i=0;i<n && !uif_map_off;i++) {
        int done=0;
        for(unsigned j=0;j<i;j++) if(holomaps[j]==holomaps[i]) done=1;   /* one holomap, two cameras: one Move */
        if(!done) {
            double last=0,before=0,after=0;
            if(!sample_read(holomaps[i]+UIF_LAST,&last,8) || !uif_virtual(last,real,base,s,step,&before,&after)) ++uif_map_skips;
            else {
                int fault=0;
                __try {
                    memcpy(holomaps[i]+UIF_LAST,&before,8);
                    uif_fn.holomap_move(holomaps[i]);
                    memcpy(holomaps[i]+UIF_LAST,&after,8);
                }
                __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {fault=1;}
                if(fault) {
                    ++uif_map_faults;uif_map_off=1;
                    if(!strcmp(uif_why,"-")) {snprintf(uif_why_text,sizeof(uif_why_text),"map_fault");uif_why=uif_why_text;}
                    break;
                }
                ++uif_maps;
            }
        }
        int fault=0;
        __try {uif_fn.refill(cameras[i],cameras[i]+UIF_BANK+(size_t)bank*UIF_BANK_STRIDE);}
        __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {fault=1;}
        if(fault) {++uif_map_faults;uif_map_off=1;if(!strcmp(uif_why,"-")) uif_why="refill_fault";break;}
        ++uif_refills;uif_map_at=rf_qpc();
    }
    } __finally {rid_scope_thread=scope;}
    uif_map_us_sum+=rf_us(rf_qpc()-t0);
}
/* Slot 6's object: the table's entry (a render-only frame masked it: the saved one), CUIController+8 with its vtable. */
static void *uif_ui_object(void) {
    unsigned char *table=NULL;void *object=NULL;
    if(!image || !sample_read(X4P(TABLE_RVA),&table,8) || !table) return NULL;
    if(rf_masked && rf_table==table && rf_saved[UIF_UI_SLOT]) object=rf_saved[UIF_UI_SLOT];
    else if(!sample_read(table+8u*UIF_UI_SLOT,&object,8)) return NULL;
    return object && uif_vt(object)==UIF_UI_VT?object:NULL;
}
/* The UI part of a pass: slot 6 as the step runs it, the probe told it is an extra frame. */
static void uif_ui_pass(void *object) {
    void (*move)(void*)=NULL;
    if(!sample_read(*(unsigned char**)object+8,&move,8) || !move) {++uif_skip_ui;return;}
    const int64_t t0=rf_qpc();
    InterlockedExchange(&uif_extra,1);
    __try {move(object);}
    __finally {InterlockedExchange(&uif_extra,0);}
    const uint64_t us=rf_us(rf_qpc()-t0);
    ++uif_ui_calls;++uif_win_ui;uif_ui_us_sum+=us;if(us>uif_ui_us_max) uif_ui_us_max=us;
    uif_ui_est_us=uif_ui_est_us?(7*uif_ui_est_us+us)/8:us;
}
/* The measurement of every slot 10 call: the first map camera's drawn entry against the last one, the picture's age. */
static void uif_measure(int kind,unsigned bank) {
    unsigned char *cameras[1],*holomaps[1];
    if(bank>1 || !uif_map_cameras(cameras,holomaps,1)) {uif_seen_valid=0;return;}
    unsigned char *block=cameras[0]+UIF_BANK+(size_t)bank*UIF_BANK_STRIDE,*entries=block+UIF_BANK_ENTRIES,entry[UIF_ENTRY];
    uint64_t capacity=0,count=0;
    if(!sample_read(block+UIF_BANK_CAPACITY,&capacity,8) || !sample_read(block+UIF_BANK_COUNT,&count,8) || !count) {uif_seen_valid=0;return;}
    if(capacity!=UIF_BANK_INLINE && !sample_read(block+UIF_BANK_ENTRIES,&entries,8)) {uif_seen_valid=0;return;}
    if(!sample_read(entries,entry,UIF_ENTRY)) {uif_seen_valid=0;return;}
    const int moved=uif_seen_valid && uif_seen_camera==cameras[0] && memcmp(entry,uif_seen_entry,UIF_ENTRY);
    memcpy(uif_seen_entry,entry,UIF_ENTRY);uif_seen_camera=cameras[0];uif_seen_valid=1;
    const int64_t now=rf_qpc();
    const uint64_t age=uif_map_at && now>uif_map_at?rf_us(now-uif_map_at):0;
    ++uif_map_frames[kind];uif_age_sum_us[kind]+=age;if(age>uif_age_max_us[kind]) uif_age_max_us[kind]=age;
    ++uif_win_frames;uif_win_age_sum_us+=age;
    if(moved) {++uif_map_moved[kind];++uif_win_moved;}
}
/* path_release's end (MoveWorker, every admitted step): slot 3 starts, the step's own map update with it. */
static void uif_step_note(void) {if(uif_mode) uif_step_at=rf_qpc();}
/* Every slot 10 call on the MoveWorker (render_rng_move), before the render wrapper: the pass in an extra frame, then the
 * measurement. word: the thread's RNG word (TLS+0x318). */
static void uif_frame(volatile uint64_t *word) {
    if(!uif_mode || !stats.active || boot_phase!=3 || GetCurrentThreadId()!=ui_thread) return;
    if(!uif_win_start) uif_win_start=rf_qpc();
    const int extra=InterlockedCompareExchange(&rf_frame_open,0,0)!=0,midstep=extra && InterlockedCompareExchange(&rmid_open,0,0)!=0;
    const int kind=midstep?UIF_MID:extra?UIF_RENDER:UIF_STEP;
    if(!uif_pins()) return;
    const unsigned bank=uif_read_bank();
    if(kind==UIF_STEP) {
        uif_map_at=uif_step_at;
        if(uif_fn.menu_shown()) {++uif_menu_steps;++uif_win_ui;}
    } else if(uif_mode==UIF_ON) {
        ++uif_frames;
        if(InterlockedCompareExchange(&uif_extra,0,0)) {++uif_nested;uif_fail("nested");finish(UIF_STOP_REASON);return;}
        unsigned char *cameras[1],*holomaps[1];
        const int menu=uif_fn.menu_shown()!=0,maps=uif_map_cameras(cameras,holomaps,1)!=0;
        if(join_catching_up()) ++uif_skip_join;
        else if(!menu && !maps) ++uif_skip_menu;
        else if(bank>1) ++uif_skip_state;
        else {
            const int split=render_rng_mode==RENDER_RNG_SPLIT;
            const uint64_t caller=*word,start=split?render_rng_state:caller;
            volatile uint64_t after=start;
            __try {
                if(split) *word=start;
                uif_maps_pass(midstep,bank);
                /* the UI only with a fullscreen menu (a HUD map never runs it); in a midstep only within the step's budget */
                const uint64_t tick_us=gate_tick_hz?1000000u/gate_tick_hz:0;
                const int fits=!midstep || uif_ui_fits((uint64_t)InterlockedCompareExchange64(&rmid_busy_us,0,0),rf_slot10_r_us,uif_ui_est_us,tick_us,
                                                       (uint64_t)InterlockedCompareExchange64(&rmid_window_mean_us,0,0));
                void *object=menu && fits?uif_ui_object():NULL;
                if(object) {uif_ui_pass(object);if(midstep) ++uif_mid_ui;else ++uif_render_ui;}
                else if(menu && !fits) ++uif_skip_budget;
                else if(menu) ++uif_skip_ui;
            } __finally {
                after=*word;
                if(split) {render_rng_state=after;*word=caller;}
            }
            const uint64_t steps=render_rng_distance(start,after);
            if(steps==UINT64_MAX) ++uif_rng_unknown;else uif_rng_steps+=steps;
            ++uif_passes;uif_stage="running";
        }
    }
    uif_measure(kind,bank);
}
/* The session's end: nothing of ours is in place outside a pass (its own __finally ends it). */
static void uif_restore(void) {
    if(uif_mode && strcmp(uif_stage,"failed")) uif_stage="stopped";
}
static int uif_status(char *out,size_t capacity) {
    const int64_t now=rf_qpc(),span=uif_win_start && now>uif_win_start?now-uif_win_start:0;
    const uint64_t span_us=rf_us(span);
    const uint64_t map_fps_x10=span_us?uif_win_moved*10000000ull/span_us:0,ui_fps_x10=span_us?uif_win_ui*10000000ull/span_us:0;
    const uint64_t win_age=uif_win_frames?uif_win_age_sum_us/uif_win_frames:0;
    int n=snprintf(out,capacity,
        "mode=%s stage=%s why=%s frames=%llu passes=%llu skips=menu:%llu/join:%llu/ui:%llu/state:%llu/budget:%llu ui_calls=%llu ui_mean_us=%llu ui_max_us=%llu "
        "ui_est_us=%llu ui_mid=%llu ui_render=%llu "
        "maps=%llu map_skips=%llu refills=%llu map_faults=%llu map_off=%d map_mean_us=%llu rng_steps=%llu rng_unknown=%llu menu_steps=%llu nested=%llu s_last_x1000=%lld "
        "map=%llu/%llu/%llu moved=%llu/%llu/%llu age_us=%llu/%llu/%llu age_max_us=%llu/%llu/%llu "
        "win_ms=%llu win_frames=%llu win_moved=%llu win_ui=%llu win_age_us=%llu map_fps_x10=%llu ui_fps_x10=%llu",
        uif_mode==UIF_ON?"on":uif_mode==UIF_OBSERVE?"observe":"off",uif_stage,uif_why,(unsigned long long)uif_frames,(unsigned long long)uif_passes,
        (unsigned long long)uif_skip_menu,(unsigned long long)uif_skip_join,(unsigned long long)uif_skip_ui,(unsigned long long)uif_skip_state,
        (unsigned long long)uif_skip_budget,(unsigned long long)uif_ui_calls,(unsigned long long)(uif_ui_calls?uif_ui_us_sum/uif_ui_calls:0),(unsigned long long)uif_ui_us_max,
        (unsigned long long)uif_ui_est_us,(unsigned long long)uif_mid_ui,(unsigned long long)uif_render_ui,
        (unsigned long long)uif_maps,(unsigned long long)uif_map_skips,(unsigned long long)uif_refills,(unsigned long long)uif_map_faults,uif_map_off,
        (unsigned long long)(uif_passes?uif_map_us_sum/uif_passes:0),(unsigned long long)uif_rng_steps,(unsigned long long)uif_rng_unknown,
        (unsigned long long)uif_menu_steps,(unsigned long long)uif_nested,(long long)(uif_s_last*1000.0),
        (unsigned long long)uif_map_frames[0],(unsigned long long)uif_map_frames[1],(unsigned long long)uif_map_frames[2],
        (unsigned long long)uif_map_moved[0],(unsigned long long)uif_map_moved[1],(unsigned long long)uif_map_moved[2],
        (unsigned long long)(uif_map_frames[0]?uif_age_sum_us[0]/uif_map_frames[0]:0),(unsigned long long)(uif_map_frames[1]?uif_age_sum_us[1]/uif_map_frames[1]:0),
        (unsigned long long)(uif_map_frames[2]?uif_age_sum_us[2]/uif_map_frames[2]:0),
        (unsigned long long)uif_age_max_us[0],(unsigned long long)uif_age_max_us[1],(unsigned long long)uif_age_max_us[2],
        (unsigned long long)(span_us/1000),(unsigned long long)uif_win_frames,(unsigned long long)uif_win_moved,(unsigned long long)uif_win_ui,
        (unsigned long long)win_age,(unsigned long long)map_fps_x10,(unsigned long long)ui_fps_x10);
    uif_win_frames=uif_win_moved=uif_win_ui=uif_win_age_sum_us=0;uif_win_start=now;
    return n>0 && (size_t)n<capacity?n:0;
}
