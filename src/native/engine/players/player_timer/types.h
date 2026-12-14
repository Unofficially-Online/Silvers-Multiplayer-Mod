/* Player timer, part: X4's code and fields (the platform's own under PT_OWN_PLATFORM), the numbers and the
 * Move's function type (the tests, the gate and the Linux twin read them; both builds). */

/* ---- X4 code ---- */

/* PT_OWN_PLATFORM (linux/gate_player_timer.h): the table, the rebase, arm, check, restore and status are
 * shared; the slot, the offsets, the pins, the thread's game time and the hook are the platform's own. */
#ifndef PT_OWN_PLATFORM
#define PT_ENTRY 0x2b33eb8u /* U::Player vtable 0x2b329a8 slot 674 */
#define PT_MOVE 0x7113e0u /* U::Player::vfunc674 */
#define PT_HEAD 0x65u /* prologue through mov r15,rcx (0x711442) */
#define PT_HEAD_SHA "424a6962b251af56b9ae7a581ba4541a79ae6566c3dd66e70ca137c7fdb6da0b"
#define PT_CHECK 0x71335bu /* deadline test, record walk and re-arm, through 0x713414 */
#define PT_CHECK_SIZE 0xb9u
#define PT_CHECK_SHA "5d029c11031597bf677aac34c109f9a855f497fb42a129b5fcd710b27890da97"
#define PT_INIT 0x6fae62u /* constructor: the first deadline, through 0x6fae99 */
#define PT_INIT_SIZE 0x37u
#define PT_INIT_SHA "918a40513ded81b214601672393bfde048983e77cae1bd967e19d98ae5b89250"
#define PT_DUE 0x8a538u /* Player: fleet rebuild deadline (double, game time) */
#define PT_AUTOPILOT_DUE 0x8a540u
#endif

/* ---- Constants ---- */

#define PT_FIRST 15.0
#define PT_OBJECTS 9u /* X4's own player and one per slot */
#define PT_STOP_REASON 142u
typedef void (*pt_fn)(void *);
