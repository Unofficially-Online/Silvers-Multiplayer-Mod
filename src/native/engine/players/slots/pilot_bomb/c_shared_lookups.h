/* Pilot bomb, shared C lookups (C in both builds: at their place in pilot_bomb.h, in the Rust build's rust.h
 * before the kept part): a guarded pointer load and the vtable entry the kept C part swaps and checks. */

static unsigned char *pbomb_load(const unsigned char *at) {
    unsigned char *p = NULL;
    return at && read_local(at, &p, 8) ? p : NULL;
}
static void **pbomb_entry(void) {
    return (void **)(X4P(PBOMB_LAUNCHER_VTABLE) + 8u * PBOMB_MOVE_SLOT);
}
