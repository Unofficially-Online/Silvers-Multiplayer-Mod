/* Anim listeners, part: X4's set-state and listener facts, the hook's pins, the row types the module, its
 * tests and its neighbours share. */

#define ANIML_SITE 0x116a2ceu /* set-state 0x116a1f0: call 0x1169a90 (controller, state), the only caller */
#define ANIML_TARGET 0x1169a90u
#define ANIML_TARGET_SIZE 0x223u
#define ANIML_TARGET_SHA "6ca3c51ed68726e7e9ba2a89fb8983c19751e7fe4a60e49530cdfc95f3d465a9"
#define ANIML_PIN 0x116a295u /* the set-state's last chunk, the call inside */
#define ANIML_PIN_SIZE 0x50u
#define ANIML_PIN_SHA "77d814665f4d32f3e3ef9981aee8efa52c1cbfaeeb50aa2578ae3ed69a6b8ee3"
#define ANIML_STUB 0x520u /* on the slots' near page, after the due lookup's (0x500) */
#define ANIML_TRAMPOLINE 0x540u /* the function's first instruction, then on at +5 */
static const unsigned char animl_head[5] = {0x48, 0x89, 0x5c, 0x24, 0x10}; /* mov [rsp+0x10],rbx */
#define ANIML_WAIT_BEGIN 0x40u /* controller: the waiting listeners, begin and end */
#define ANIML_WAIT_END 0x48u
#define ANIML_CACHE_LO 0x3d4a80u /* U::Component::BuildCache, its runtime function [0x3d4a80, 0x3d517f) */
#define ANIML_CACHE_HI 0x3d517fu
#define ANIML_CACHE_SIZE 0x6ffu /* the join's pin of its start (session/join/join.h) */
#define ANIML_CACHE_SHA "c8bd534299f639285476f5738e8674a4e14dec04d8004b792eadfa11d92ec91c"
#define ANIML_FRAMES 32u
typedef void (*animl_fn)(void *controller, void *state);
#define ANIML_RING 4096u
/* A diagnostic build may keep more of a served post's stack (-DANIML_ROW_FRAMES=20u). */
#ifndef ANIML_ROW_FRAMES
#define ANIML_ROW_FRAMES 8u
#endif
typedef struct {
    uint64_t tick, state, owner;
    uint32_t scope, count, classes[4], frames[ANIML_ROW_FRAMES];
} animl_row;
#define ANIMW_MAX 8u
#define ANIMW_RING 8192u
typedef struct {
    uint64_t tick, owner, state;
    uint32_t scope, frames[8];
} animw_row;
