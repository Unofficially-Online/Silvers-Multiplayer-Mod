/* Boot hold part: X4's call, Move, the director and the thunk slot (the Linux gate names its own), and the
 * original's type. Included first by session/boot_hold.h and by the generated rust.h. */

/* The Linux gate (linux/gate_boot_hold.h) defines the director, and its own patch of Move. */
#ifndef BOOT_HOLD_OWN_PLATFORM
#define BOOT_HOLD_SITE 0x9fe093u
#define BOOT_HOLD_WORD 0x9fe090u
#define BOOT_HOLD_MOVE 0x106d250u
#define BOOT_HOLD_DIRECTOR 0x6cf15f0u
#define BOOT_HOLD_THUNK 2032u
#endif
typedef void (*boot_hold_fn)(void *);
