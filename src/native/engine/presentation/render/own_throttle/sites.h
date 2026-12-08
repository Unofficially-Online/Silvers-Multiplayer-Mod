/* Own throttle, part: the X4 facts it reads, GetPlayerSpeed's hook site and its state, and the pins. */

/* ---- X4 facts: the bank and the input IDs ---- */

#define OTHR_SETPOINT 0x2f4b75cu
#define OTHR_DESIRED 0x2f4b760u
#define OTHR_SMOOTHED 0x2f4b764u
#define OTHR_MIN 0x2f4b768u
#define OTHR_MAX 0x2f4b76cu
#define OTHR_STEP_LAST 0x2f4b774u
#define OTHR_HOLD_UNTIL 0x2f4b778u /* a double: game time */
#define OTHR_RAMP_BASE 0x2f4b780u
#define OTHR_MATCH 0x2f4b786u
#define OTHR_LINEAR_Z 0x2f4b790u
#define OTHR_FULL_STOP 0x2f4b7d0u
#define OTHR_AUTOPILOT 0x2f4b7d8u
#define OTHR_FLIGHT 0x2f4b828u
#define OTHR_HIGHWAY 0x6b661d0u
#define OTHR_RATE_UP 0x31be67cu
#define OTHR_RATE_DOWN 0x31be680u
#define OTHR_BOOST_TOGGLE 0x38f52d7u
#define OTHR_ID_STOP 0x7bu
#define OTHR_ID_TRAVEL 0x12fu
#define OTHR_ID_ACCELERATE 0xdu
#define OTHR_ID_DECELERATE 0xeu
#define OTHR_ID_FULL_FORWARD 0xfu
#define OTHR_ID_FULL_REVERSE 0x10u
#define OTHR_ID_BOOST 0x11u
#define OTHR_ID_INVERT 0x5au
#define OTHR_ID_MATCH 0x5bu
#define OTHR_ID_AXIS 4u
#define OTHR_ID_WHEEL 0xau

/* ---- GetPlayerSpeed's hook: the site and its state ---- */

/* The HUD's GetPlayerSpeed: its entry jumps to othr_speed_hook, which runs it through a trampoline on the
 * near page and replaces its first five answers on the Lua stack. The HUD's scripts see no global of the
 * probe's. */
#define OTHR_SPEED_RVA 0xb0c0a0u
#define OTHR_SPEED_PROLOGUE 6u /* push rbx (REX); push rbp; push rsi; push r15: no rip-relative bytes */
#define OTHR_PAGE 0x1000u
#define OTHR_STUB 0x20u
static const unsigned char othr_speed_bytes[OTHR_SPEED_PROLOGUE] = {0x40, 0x53, 0x55, 0x56, 0x41, 0x57};
static unsigned char *othr_page, othr_patched[5];
static int othr_hooked, othr_hook_restored = 1;
static int (*othr_speed_original)(lua_State *);
static int (*othr_lua_gettop)(lua_State *);
static int (*othr_lua_toboolean)(lua_State *, int);
static void (*othr_lua_replace)(lua_State *, int);
static void (*othr_lua_pushboolean)(lua_State *, int);
/* The hook's counters: UI thread. */
static uint64_t othr_hook_calls, othr_hook_short, othr_hook_thread;
static double othr_now_override; /* tests */
/* the game time one admitted tick advances, from othr_now in the probe's frame */
static double othr_dt, othr_last_now;
/* Counters of the status row: UI thread. */
static uint64_t othr_calls, othr_adjusted, othr_outside, othr_stale, othr_frames, othr_partial,
        othr_abstains[OTHR_ABSTAINS], othr_confirmed[OTHR_CHANNELS], othr_refused[OTHR_CHANNELS],
        othr_unseen[OTHR_CHANNELS], othr_motion_paths, othr_motion_refused, othr_rows_written;
/* The last call's answer, for the row. */
static struct {
    uint64_t tick;
    double s_sim, s_shown, t_sim, t_shown, actual_sim, actual_shown, mps_sim, mps_shown, dv;
    int b_sim, b_shown, tr_sim, tr_shown, valid;
    unsigned calls;
    double mps_lo, mps_hi, shown_lo, shown_hi;
    int resp;
    double resp_target;
} othr_last;

/* ---- Pins ---- */

/* The code this reads the meaning of (SHA-256 of the 9.00 bytes). */
static const struct {
    unsigned rva, size;
    const char *sha;
} othr_pin_table[] = {
        {0xb0c0a0u, 0x38eu,
         "61b187dcbf063f8453093a013fb57e1a927f95f21e83a8531e8f37088bab2646"}, /* GetPlayerSpeed: its eight answers */
        {0xd8c650u, 0x116u,
         "19362c7be9178685085334818e82a44c390bfeb02b1780a80770897a254fa30d"}, /* vfunc13: targeted */
        {0xd88fe0u, 0x55bu,
         "d30e434ac0bf2d4c61a5a06581240bf18a7560759775b206c42d690d611d8355"}, /* the ramp, the hold at zero */
        {0xd98251u, 0xc5u,
         "2bb54aeeb4c0e252007784343379134caa6e63c38195b146b9a15d879d6b0b77"}, /* vfunc33: the smoothing */
        {0xd872c0u, 0x21cu,
         "068423e11242eb2eba525e54d29e6e55babf25021d44dc3a2caea6053a4787f4"}, /* accelerate / decelerate */
        {0xd874dcu, 0x107u,
         "82ffe006c99a5af220ff2a47a9397284bab0fa98f18423eb60d6bc6c0cbf911c"}, /* full forward */
        {0xd877a7u, 0xc0u,
         "1a5c6f39cfc86f635e006a0a5bb09240197c515049d7b378c1852f83e6b9dfa3"}, /* boost: hold or toggle, the setpoint 1 */
        {0xd88469u, 0x75u, "c914d1350cd1e210ec0b503df24959e8ae45cf1c8ead4badbe77d8161121efa7"}, /* wheel */
        {0xd88314u, 0x155u,
         "0e923c9ab81e5f2c2eb590e9fe6fecc3f6fa73ce4d2060b7133f7ae0c84f4cad"}, /* throttle axis */
        {0xd954e7u, 0xf2u,
         "d9453b582a300ffd3fa992ae6c95555b895689d3df2284f7e0073501c2eebdb4"}, /* the key step */
        {0xea6730u, 0x31au,
         "08866f0485770090f2ba957feb0f01c9066e60997a6ab832c54386dd338648bd"}, /* the actual speed fraction */
        {0x6dd1d0u, 0x180u,
         "e80f1ea6d0bbe6540955185acb02e219e33180a9fde46efac88ade18e767aecc"}}; /* the forward speed */
#define OTHR_PINS (sizeof(othr_pin_table) / sizeof(*othr_pin_table))
static int othr_pins_checked; /* 0 unchecked, 1 verified, -1 refused */
/* 1 when every pinned function is X4's; checked once. */
static int othr_pins(void) {
    if (!othr_pins_checked) {
        int ok = 1;
        for (unsigned i = 0; ok && i < OTHR_PINS; i++) {
            ok = hash_ok(X4P(othr_pin_table[i].rva), othr_pin_table[i].size, othr_pin_table[i].sha);
        }
        othr_pins_checked = ok ? 1 : -1;
    }
    return othr_pins_checked == 1;
}
