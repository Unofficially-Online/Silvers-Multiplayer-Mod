#include "presentation/render/character_play/c_shared_state.h"

/* U::NPC's slot 619, through its vtable entry: the activating NPC noted for the call. */
static uint64_t cplay_activate(void *self, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6,
                               uint64_t a7, uint64_t a8) {
    const cplay_activate_fn original = cplay_activate_override
                                               ? cplay_activate_override
                                               : (cplay_activate_fn)(void *)(X4P(CPLAY_ACTIVATE));
    if (GetCurrentThreadId() != ui_thread) {
        return original(self, a2, a3, a4, a5, a6, a7, a8);
    }
    void *const outer = cplay_activating;
    cplay_activating = self;
    ++cplay_activations;
    volatile uint64_t result = 0;
    __try {
        result = original(self, a2, a3, a4, a5, a6, a7, a8);
    } __finally {
        cplay_activating = outer;
    }
    return result;
}
/* The NPC vtable's entry to cplay_activate (on) or back to X4's, by compare-and-swap. */
static void cplay_activate_install(int on) {
    unsigned char *slot = X4P(CPLAY_NPC_VTABLE) + CPLAY_ACTIVATE_SLOT;
    DWORD old, ignored;
    void *from = on ? (void *)(X4P(CPLAY_ACTIVATE)) : (void *)cplay_activate,
         *to = on ? (void *)cplay_activate : (void *)(X4P(CPLAY_ACTIVATE));
    if (on == cplay_activate_installed || !VirtualProtect(slot, 8, PAGE_READWRITE, &old)) {
        return;
    }
    if (InterlockedCompareExchangePointer((void *volatile *)slot, to, from) == from) {
        cplay_activate_installed = on;
    }
    VirtualProtect(slot, 8, old, &ignored);
}
/* The asking body's portable ID for the rows: the activating NPC, else the moving body.
 * 0: none, or no portable ID. */
static uint64_t cplay_asker_id(void) {
    if (cplay_activating) {
        uint64_t runtime = 0;
        unsigned klass = 0;
        return read_local((unsigned char *)cplay_activating + 8, &runtime, 8) && runtime
                       ? world_identity_key(runtime, &klass)
                       : 0;
    }
    return bclk_inside ? bclk_npc : 0;
}
/* The asking body's attention level, 0..11. CPLAY_LEVEL_PLAYER for a player's body in its Move.
 * CPLAY_LEVEL_NONE outside an NPC's activation and a body's Move, or when unreadable. */
static int cplay_asker_level(void) {
    unsigned char *object = cplay_activating;
    if (!object) {
        if (!bclk_inside || !bclk_self) {
            return CPLAY_LEVEL_NONE;
        }
        if (bclk_site == MRNG_PLAYER) {
            return CPLAY_LEVEL_PLAYER;
        }
        object = bclk_self;
    }
    for (unsigned depth = 0; object && depth < 8; depth++) {
        unsigned char own = 0;
        int level = 0;
        if (!read_local(object + 0xd1, &own, 1)) {
            return CPLAY_LEVEL_NONE;
        }
        if (own) {
            if (!read_local(object + 0x1ec, &level, 4) || level < 0 || level > 11) {
                return CPLAY_LEVEL_NONE;
            }
            return level;
        }
        if (!read_local(object + 0x70, &object, 8)) {
            return CPLAY_LEVEL_NONE;
        }
    }
    return CPLAY_LEVEL_NONE;
}
/* An NPC's activation is judged by cplay_near_activation (when set), its Moves and plays by cplay_near. */
static int cplay_level_far(int level) {
    const int rule = cplay_activating && cplay_near_activation > 0 ? cplay_near_activation : cplay_near;
    return rule > 0 && level >= 0 && level <= 11 && level < rule;
}
/* The per-level counters' index of a level. */
static unsigned cplay_level_index(int level) {
    return level == CPLAY_LEVEL_PLAYER ? 12u : level < 0 ? 0u : (unsigned)level + 1u;
}
