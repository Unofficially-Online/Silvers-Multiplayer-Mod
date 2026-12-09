/* Hazard check, part: the module's constants and types; it defines no variable and no function.
 * Included first by hazard_check.h. The Rust port's shell (rust.h) includes it too, so C and Rust read one
 * layout. */

/* ---- X4 facts ---- */

#define HZC_BLOCK 0x711cbcu /* U::Player::vfunc674: the clock call .. the click's re-arm (through 0x712101) */
#define HZC_BLOCK_SIZE 0x445u
#define HZC_BLOCK_SHA "510c7ff5166651773abafa2100dceb0d572e5c5a616c05f672ef66251b2cf51d"
#define HZC_INIT 0x6fae1bu /* the constructor: -1.0 into +0x8a4d8, +0x8a4e0, +0x8a4f0, +0x8a4f8 */
#define HZC_INIT_SIZE 0x26u
#define HZC_INIT_SHA "03435aee53a1f81a10fa418ab7506f5e5cb8b6c0ab702033f9b7811b8ef0a57d"
#define HZC_CLOCK 0xe9f90u /* TimerBase's real time under its lock */
#define HZC_CLOCK_SIZE 0x39u
#define HZC_CLOCK_SHA "ae6892af6cb95a48d9756135fc891531d4f3aefceb69dc7b9f6d88a965f1cf19"
#define HZC_DUE X4_OFF_PLAYER_HAZARD_CHECK_DUE /* Player: the hazard check's deadline (real time) */
#define HZC_CLICK_DUE X4_OFF_PLAYER_HAZARD_CLICK_DUE /* Player: the warning click's deadline (real time) */
/* Player: the click interval of the last check, -1.0 outside warning distance */
#define HZC_INTERVAL X4_OFF_PLAYER_HAZARD_CLICK_INTERVAL
#define HZC_HOLD X4_OFF_PLAYER_REGION_MUSIC_HOLD /* Player: the region music's hold (real time) */
#define HZC_NOW (-1.0) /* X4's own value for "check now" (the constructor's) */
#define HZC_TIE 1e-6
#define HZC_INDEXES 10u /* 0 (no place) and the timer's table (PT_OBJECTS) */
#define HZC_STOP_REASON 253u

/* Two sites of the block are re-pointed for players 2..N (players/slots/pilot_death.h, the computer's player signals and the
 * warning's click): the six bytes before the signal post's call (mov rdx,rsi; mov rcx,rdi at HZC_POST_MOVS) become a
 * jump to a stub of that module, and the click's sound call (HZC_CLICK_CALL) a call of its wrapper. The block's hash
 * reads each as X4's while it is exactly that patch (hzc_post_patched / hzc_click_patched, set when it is made). */
#define HZC_POST_MOVS 0x711e58u
#define HZC_CLICK_CALL 0x7120c5u

/* ---- Types ---- */

typedef double (*hzc_clock_fn)(void);
