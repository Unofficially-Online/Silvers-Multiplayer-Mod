/* Pilot present, part: a walking slot's on-foot state in the scope: its interactables, the floor of its
 * first-person controller and its inventory. */

/* ---- A walking slot's interactables, floor and inventory ---- */

/* While this client's slot walks, the scope puts P_k's interactables list and inventory on X4's player and
 * P_k's floor words into the player's first-person controller, so the actions X4 offers (a transporter
 * terminal, a station's control panel) test slot k's player. Slot 1's go back at the exit; a word changed
 * in a scope is counted (foot=scopes/moved) and carried nowhere. */
#define PRES_FOOT_LIST 0x8a698u /* Player: the interactables list (head, count) */
#define PRES_FOOT_INVENTORY 0x398u /* Player: its inventory */
#define PRES_FOOT_LIST_SIZE 16u
#define PRES_FOOT_FLOOR 0x380u /* FirstPersonController: component, part, component id, part */
#define PRES_FOOT_FLOOR_SIZE 0x20u
static unsigned char pres_foot_list_saved[PRES_FOOT_LIST_SIZE], pres_foot_floor_saved[PRES_FOOT_FLOOR_SIZE],
        *pres_foot_ctl;
static unsigned pres_foot_list_at,
        pres_foot_floor_at; /* 0: off; the two offsets with the real image (pres_use_image), a test's own */
static unsigned pres_foot_inventory_at; /* 0: off; PRES_FOOT_INVENTORY with the real image */
static unsigned char *pres_foot_inventory_saved;
static int pres_foot_open;
static volatile LONG64 pres_foot_scopes, pres_foot_moved;
static void pres_foot_enter(unsigned char *p1, const pslot_slot *s, unsigned k) {
    unsigned char *fpc = s->walking ? pfslot_walking_fpc(k) : NULL, *ctl = NULL;
    void *vt = NULL;
    pres_foot_open = 0;
    if (!pres_foot_list_at || !pres_foot_floor_at) {
        return;
    }
    if (!fpc || !read_local(p1 + PEYE_MOVEMENT, &ctl, 8) || !ctl || ctl == fpc || !read_local(ctl, &vt, 8) ||
        (vt != (void *)peye_fpc_stock && vt != (void *)&peye_vt[1])) {
        return;
    }
    memcpy(pres_foot_list_saved, p1 + pres_foot_list_at, PRES_FOOT_LIST_SIZE);
    memcpy(p1 + pres_foot_list_at, s->player + pres_foot_list_at, PRES_FOOT_LIST_SIZE);
    memcpy(pres_foot_floor_saved, ctl + pres_foot_floor_at, PRES_FOOT_FLOOR_SIZE);
    memcpy(ctl + pres_foot_floor_at, fpc + pres_foot_floor_at, PRES_FOOT_FLOOR_SIZE);
    if (pres_foot_inventory_at) {
        memcpy(&pres_foot_inventory_saved, p1 + pres_foot_inventory_at, 8);
        memcpy(p1 + pres_foot_inventory_at, s->player + pres_foot_inventory_at, 8);
    }
    pres_foot_ctl = ctl;
    pres_foot_open = 1;
    InterlockedIncrement64(&pres_foot_scopes);
}
static void pres_foot_leave(unsigned char *p1, const pslot_slot *s) {
    if (!pres_foot_open) {
        return;
    }
    pres_foot_open = 0;
    if (memcmp(p1 + pres_foot_list_at, s->player + pres_foot_list_at, PRES_FOOT_LIST_SIZE)) {
        InterlockedIncrement64(&pres_foot_moved);
    }
    memcpy(p1 + pres_foot_list_at, pres_foot_list_saved, PRES_FOOT_LIST_SIZE);
    if (pres_foot_inventory_at) {
        if (memcmp(p1 + pres_foot_inventory_at, s->player + pres_foot_inventory_at, 8)) {
            InterlockedIncrement64(&pres_foot_moved);
        }
        memcpy(p1 + pres_foot_inventory_at, &pres_foot_inventory_saved, 8);
    }
    memcpy(pres_foot_ctl + pres_foot_floor_at, pres_foot_floor_saved, PRES_FOOT_FLOOR_SIZE);
}
