/* The initial digest and FrameTick signature shared by the gate and its tests. */

static char initial_state_digest[65];
typedef void (*tick_fn)(void *, unsigned char);
