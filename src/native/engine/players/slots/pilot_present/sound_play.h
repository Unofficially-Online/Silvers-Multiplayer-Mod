/* Pilot present, part: a sound's first play, deferred to X4's sound update in the scope (stop 223). */

/* ---- A sound's first play (native_gate_sound_play_scope) ---- */

/* X4 places and measures a new voice when it plays it at its start, and stops a one-shot out of range for
 * good. Most sounds start in the simulation, outside every scope, so client k measured slot k's own shots
 * from slot 1's view. On client k the play jumps to a stub: a placed voice with an emitter that starts
 * outside the scope keeps its play bit, and X4's sound update plays it in the scope, from slot k's view, at
 * the start of its sample. Every other voice plays at once. The play draws nothing. */
/* je 0x14e94d3; xor edx,edx; mov rcx,r13 (then call 0x14efac0 at 0x14e94ce) */
#define PRES_PLAY_SITE 0x14e94c7u
#define PRES_PLAY_SIZE 7u
#define PRES_PLAY_CALL 0x14e94ceu /* the call of the play */
#define PRES_PLAY_AFTER 0x14e94d3u /* mov eax,[r13+8]: the start's answer */
#define PRES_PLAY_STUB 0xc00u /* on the slots' near page (free from 0xaa0 to 0xcff, 24 Nov), PSND_STUB_ROOM */
#define PRES_PLAY_FN 0x14efac0u
#define PRES_PLAY_FN_SIZE 0x496u
#define PRES_PLAY_FN_SHA "c1d3c08310976d425a92e08b3b3e51deb5ac00fbf2b641741fbc00cb414ffb94"
#define PRES_VOICE_UPDATE 0x14f1500u
#define PRES_VOICE_UPDATE_SIZE 0x238u
#define PRES_VOICE_UPDATE_SHA "80dba5135c4850c42fd6a757a1d1a99890fb4dbaa199bd48c27cc4368296da05"
#define PRES_VOICES 0x14f6700u /* XSfx::Base::Move's loop over every voice: 0x14f1500 for each */
#define PRES_VOICES_SIZE 0x2bfu
#define PRES_VOICES_SHA "fabbdee3f70f2fc975b9a1be68ace8237809e8bc7ed3bcba3b9d6135134cc125"
#define PRES_VOICE_FLAGS 0xe8u
#define PRES_VOICE_PLACED 0x60u /* byte: a 3D voice */
#define PRES_VOICE_EMITTER 0x80u
#define PSCTX_STOP_REASON 223u /* player sound context: the play site, the own ship's sound set */
static const unsigned char pres_play_head[PRES_PLAY_SIZE] = {0x74, 0x0a, 0x33, 0xd2, 0x49, 0x8b, 0xcd};
/* The stub's tail: test al,al; jz +0x13 (over X4's two instructions and the jump to the call);
 * xor edx,edx; mov rcx,r13 (X4's own). psnd_stub jumps to the call; the stub ends with the jump past it. */
static const unsigned char pres_play_tail[9] = {0x84, 0xc0, 0x74, 0x13, 0x33, 0xd2, 0x49, 0x8b, 0xcd};
static const unsigned char pres_play_load[3] = {0x4c, 0x89, 0xe9}; /* mov rcx,r13: the voice */
static int pres_play, pres_play_installed;
static unsigned char pres_play_patched[PRES_PLAY_SIZE];
static volatile LONG64 pres_play_starts, pres_play_deferred;
static int pres_play_pins(void) {
    return pres_source_pins() && !memcmp(X4P(PRES_PLAY_SITE), pres_play_head, PRES_PLAY_SIZE) &&
           X4P(PRES_PLAY_CALL)[0] == 0xe8 &&
           X4REL(PRES_PLAY_AFTER, *(const int32_t *)(X4P(PRES_PLAY_CALL) + 1)) == PRES_PLAY_FN &&
           hash_ok(X4P(PRES_PLAY_FN), PRES_PLAY_FN_SIZE, PRES_PLAY_FN_SHA) &&
           hash_ok(X4P(PRES_VOICE_UPDATE), PRES_VOICE_UPDATE_SIZE, PRES_VOICE_UPDATE_SHA) &&
           hash_ok(X4P(PRES_VOICES), PRES_VOICES_SIZE, PRES_VOICES_SHA);
}
/* 1: X4 plays the voice now; 0: not now (its play bit clear, or X4's sound update in the scope plays it). */
static uintptr_t pres_play_rule(const unsigned char *voice) {
    uint32_t flags = 0;
    unsigned char placed = 0;
    const void *emitter = NULL;
    if (!voice || !read_local(voice + PRES_VOICE_FLAGS, &flags, 4) || !(flags & 1u)) {
        return 0; /* X4's je */
    }
    InterlockedIncrement64(&pres_play_starts);
    if (!pres_play_installed || !pres_slot || !pres_active || !pres_sound_installed ||
        !pslots[pres_slot].seated) {
        return 1;
    }
    if (pres_open && GetCurrentThreadId() == ui_thread) {
        return 1; /* in the scope: placed from this client's view */
    }
    if (!read_local(voice + PRES_VOICE_PLACED, &placed, 1) || !placed ||
        !read_local(voice + PRES_VOICE_EMITTER, &emitter, 8) || !emitter) {
        return 1;
    }
    InterlockedIncrement64(&pres_play_deferred);
    return 0;
}
/* The play's stub into p (room bytes): the rule's answer in rax (nothing else changed), then X4's two
 * instructions and X4's call (`call`), or the jump past it (`after`). The bytes written; 0 when they do
 * not fit. */
static unsigned pres_play_stub(unsigned char *p, unsigned room, const void *fn, const void *call,
                               const void *after) {
    const unsigned n = psnd_stub(p, room, pres_play_load, sizeof(pres_play_load), fn, PSND_OUT_RAX, 0,
                                 pres_play_tail, sizeof(pres_play_tail), call);
    if (!n || n + 14u > room) {
        return 0;
    }
    return n + pview_abs_jump(p + n, after);
}
static int pres_play_install(void) {
    DWORD old, ignored;
    unsigned char stub[PSND_STUB_ROOM];
    if (pres_play_installed) {
        return 1;
    }
    if (!pslot_page || memcmp(X4B(pnat_base, PRES_PLAY_SITE), pres_play_head, PRES_PLAY_SIZE)) {
        return 0;
    }
    const unsigned n = pres_play_stub(stub, sizeof(stub), (const void *)pres_play_rule,
                                      X4B(pnat_base, PRES_PLAY_CALL), X4B(pnat_base, PRES_PLAY_AFTER));
    if (!n) {
        return 0;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(pslot_page + PRES_PLAY_STUB, 0xcc, PSND_STUB_ROOM);
    memcpy(pslot_page + PRES_PLAY_STUB, stub, n);
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    if (!psnd_unwind(PRES_PLAY_SITE, pslot_page + PRES_PLAY_STUB, n, 0)) {
        return 0;
    }
    const int32_t rel = (int32_t)((intptr_t)(pslot_page + PRES_PLAY_STUB) -
                                  (intptr_t)(X4B(pnat_base, PRES_PLAY_SITE) + 5));
    pres_play_patched[0] = 0xe9;
    memcpy(pres_play_patched + 1, &rel, 4);
    pres_play_patched[5] = pres_play_patched[6] = 0x90;
    if (!pview_cas(PRES_PLAY_SITE, pres_play_head, pres_play_patched, PRES_PLAY_SIZE)) {
        return 0;
    }
    pres_play_installed = 1;
    return 1;
}
static void pres_play_uninstall(void) {
    if (!pres_play_installed) {
        return;
    }
    pres_play_installed = 0; /* the rule plays every voice at once from here on */
    if (!pview_cas(PRES_PLAY_SITE, pres_play_patched, pres_play_head, PRES_PLAY_SIZE)) {
        pres_play_installed = 1; /* not ours: the check names it */
    }
}
static int pres_play_intact(void) {
    return !pres_play_installed || !memcmp(X4B(pnat_base, PRES_PLAY_SITE), pres_play_patched, PRES_PLAY_SIZE);
}
