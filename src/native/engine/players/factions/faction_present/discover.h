/* Faction present, part: discoveries of a player's own ships. */

/* ---- Discoveries ---- */

/* X4 makes the spaces a ship enters known only to X4's player faction. After X4's recompute of a view point's
 * ship at each re-parent, a ship of a player's own faction makes its zone, sector and cluster known to that
 * faction, by X4's own SetKnown. */
#define FPRES_SET_KNOWN_SLOT 758u
#define FPRES_IS_CLASS_SLOT 573u
static volatile LONG64 fpres_discovered;
static int fpres_discover_on; /* native_gate_faction_discover (gate.faction_discover) */
static void (*fpres_set_known_test)(void *space, void *faction); /* tests: X4's SetKnown */
/* The zone, sector and cluster above object, known to its owner when that is a player's own faction. */
static void fpres_discover(void *object) {
    if (!fpres_armed || !fpres_discover_on || !object) {
        return;
    }
    unsigned char *owner =
            (unsigned char *)(fpres_owner_test ? fpres_owner_test(object) : uitrade_owner(object));
    void *player = fpres_true_player();
    if (!owner || owner == (unsigned char *)player || !fpres_pool_faction(owner)) {
        return;
    }
    static const int classes[3] = {0x6d, 0x58, 0x0f}; /* zone, sector, cluster */
    unsigned char *a = NULL;
    if (!read_local((unsigned char *)object + 0x70, &a, 8)) {
        return;
    }
    for (unsigned depth = 0, found = 0; a && depth < 16 && found < 3; depth++) {
        void **vtable = *(void ***)a;
        for (unsigned c = 0; c < 3; c++) {
            if (((unsigned char (*)(void *, int))vtable[FPRES_IS_CLASS_SLOT])(a, classes[c])) {
                if (fpres_set_known_test) {
                    fpres_set_known_test(a, owner);
                } else {
                    ((void (*)(void *, void *, unsigned char))vtable[FPRES_SET_KNOWN_SLOT])(a, owner, 1);
                }
                InterlockedIncrement64(&fpres_discovered);
                found++;
                break;
            }
        }
        if (!read_local(a + 0x70, &a, 8)) {
            break;
        }
    }
}
