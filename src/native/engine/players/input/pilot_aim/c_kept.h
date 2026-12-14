/* Pilot aim, kept C part (C in both builds: pilot_aim.h includes it before install.h, the Rust build's
 * rust.h at its end): the vtable entries X4 calls that answer by their caller's return address
 * (__builtin_return_address has no Rust form in the core: RESHAPE CORE-REQUESTS "pilot_aim"), the table
 * of the entries we take (each: the vtable, the slot, X4's function there, ours; all but the last are the
 * Mindless vtable's, the last U::Weapon's) and an entry's place. The getters call the answers by their
 * C names. */

__attribute__((noinline)) static unsigned char paim_player_get(void *controller) {
    return paim_player_answer(controller, (uintptr_t)__builtin_return_address(0));
}
__attribute__((noinline)) static float paim_reach_get(void *controller) {
    return paim_distance_answer(controller, 0, (uintptr_t)__builtin_return_address(0));
}
__attribute__((noinline)) static float paim_target_distance_get(void *controller) {
    return paim_distance_answer(controller, 1, (uintptr_t)__builtin_return_address(0));
}
__attribute__((noinline)) static unsigned char paim_dot_get(void *weapon) {
    return paim_dot_answer(weapon, (uintptr_t)__builtin_return_address(0));
}
__attribute__((noinline)) static void **paim_via_get(void *controller, void **out, void *weapon) {
    return paim_via_answer(controller, out, weapon, (uintptr_t)__builtin_return_address(0));
}
__attribute__((noinline)) static unsigned char paim_locked_get(void *controller) {
    return paim_locked_answer(controller, (uintptr_t)__builtin_return_address(0));
}

static const struct {
    unsigned vtable, slot, target;
    void *ours;
    const char *why;
} paim_entries[] = {
        {PFIRE_MINDLESS_VTABLE, PAIM_MANUAL_SLOT, PAIM_NOT_MANUAL, (void *)paim_manual_get, "vtable_manual"},
        {PFIRE_MINDLESS_VTABLE, PAIM_TARGET_SLOT, PAIM_NO_TARGET, (void *)paim_target_get, "vtable_target"},
        {PFIRE_MINDLESS_VTABLE, PAIM_VTABLE_SLOT, PAIM_MINDLESS_AIM, (void *)paim_aim, "vtable_aim"},
        {PFIRE_MINDLESS_VTABLE, PAIM_VIA_SLOT, PAIM_TARGET_VIA, (void *)paim_via_get, "vtable_via"},
        {PFIRE_MINDLESS_VTABLE, PAIM_LOCK_SLOT, PAIM_NOT_MANUAL, (void *)paim_locked_get, "vtable_lock"},
        {PFIRE_MINDLESS_VTABLE, PAIM_PLAYER_SLOT, PAIM_NOT_MANUAL, (void *)paim_player_get, "vtable_player"},
        {PFIRE_MINDLESS_VTABLE, PAIM_REACH_SLOT, PAIM_ONE, (void *)paim_reach_get, "vtable_reach"},
        {PFIRE_MINDLESS_VTABLE, PAIM_TARGET_DISTANCE_SLOT, PAIM_ONE, (void *)paim_target_distance_get,
         "vtable_distance"},
        {PFIRE_WEAPON_VTABLE, PAIM_DOT_SLOT, PAIM_DOT_ASKED, (void *)paim_dot_get, "vtable_dot"}};
_Static_assert(sizeof(paim_entries) / sizeof(*paim_entries) == PAIM_ENTRIES, "PAIM_ENTRIES");

/* Entry i's place in its vtable. */
static void **paim_entry(unsigned i) {
    return (void **)(X4B(pnat_base, paim_entries[i].vtable) + paim_entries[i].slot);
}
