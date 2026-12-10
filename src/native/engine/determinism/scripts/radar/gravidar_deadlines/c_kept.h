/* Gravidar deadlines, kept C part (included by gravidar_deadlines.h in the C build and by rust.h in
 * the Rust build): the Move hook X4 calls through U::Sector's slot (the TEB read stays out of the
 * scope's SEH funclet), the pins and the slot check. The hook calls gdl_run by its C name.
 * RESHAPE CORE-REQUESTS: gravidar_deadlines. */

#ifndef GDL_OWN_PLATFORM
/* noinline keeps the TEB read out of the SEH funclet of the scope. */
static __attribute__((noinline)) unsigned char *gdl_tls(void) {
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    return slots ? (unsigned char *)slots[0] : NULL;
}
#endif
static __attribute__((noinline)) void gdl_move(void *self) {
    gdl_run((gdl_move_fn)(X4P(GDL_MOVE)), gdl_tls(), self);
}

/* ---- Pins, arming, ownership ---- */

#ifdef GDL_OWN_PLATFORM
static int gdl_pinned(void);
#else
/* Sector::Move (field/deadline/attention layout, the FloatState draw), the
 * slot, the unit constructor's -1 times, the unit apply and the table lookup. */
static int gdl_pinned(void) {
    return hash_ok(X4P(GDL_MOVE), GDL_MOVE_LENGTH,
                   "f09165f450b152e0f9d4aa10e0375599321552303a81e30106fa73172145c8d4") &&
           hash_ok(X4P(GDL_UNIT_CTOR), GDL_UNIT_CTOR_LENGTH,
                   "121342d781b4f419cbb4dd624a273bca4c12dd65ba6965f113f4d77239ce83bd") &&
           hash_ok(X4P(GRAVIDAR_UNIT_APPLY), 2262,
                   "a1f8ae33a9b8c9494c231878651d7a146767b3a44b5fd94f651afcafc04ab6df") &&
           hash_ok(X4P(X4_RVA_GRAVIDAR_FIND_UNIT), 181,
                   "43ced4fa9f55c0b96d47b6f3252a10fe3fcf3c7d6b9d95042f242ff9d9671840") &&
           *(void **)(X4P(GDL_SLOT)) == (void *)(X4P(GDL_MOVE));
}
#endif
static int gdl_owned(void) {
    return !gdl_installed || *(void **)(X4P(GDL_SLOT)) == (void *)gdl_move;
}
