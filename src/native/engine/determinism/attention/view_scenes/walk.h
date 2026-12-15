/* View scenes, part: the walking character's scene. */

/* ---- The walking character's scene ---- */

/* A teleport's arrival (native_gate_teleport_arrival_scene; players/slots/pilot_teleport/apply.h, board.h):
 * P_k is moved into a room inside the tick while its latched view point stays in the sector it left until the
 * next latch; its walking character is moved into its zone's scene before each walking update
 * (vsc_fpc_rescene), and with no scene there it stayed in the old sector and fell. The arrival is noted (the
 * room, the slot's view index) until the next latch and makes its sector's table scene at once
 * (vsc_lazy_scene takes it as a latched view point there), anchored at the room's zone. The same tick on every
 * client.
 * Status arrival:<noted>/<scenes made>. */
static void vsc_arrival_note(unsigned slot, void *room) {
    if (!vsc_arrival_on || !vsc_armed || !room || slot < 2 ||
        !InterlockedCompareExchange(&vsc_active, 0, 0)) {
        return;
    }
    for (unsigned i = 1; i < view_count && i < VIEW_MAX; i++) {
        if (view_slots[i] != slot) {
            continue;
        }
        vsc_arrival_room = room;
        vsc_arrival_view = i;
        ++vsc_arrivals;
        /* The first placement can precede the latch: the character gets a destination scene now. Making the
         * scene alone does not perform the player's room entry. */
        void *const zone = rc_ancestor(room, 0x6d), *const sector = rc_ancestor(room, 0x58);
        if (zone && sector && !vsc_scene_of(zone)) {
            (void)vsc_lazy_scene(sector);
        }
        return;
    }
}

/* Before a walking update (players/on_foot/pilot_foot_slots.h, X4's own FPC and each walking slot's in its
 * scope): the FPC's character into the scene its player's zone answers now, when it was made in another. The
 * character is X4's JPH::CharacterVirtual behind the wrapper at FPC+0x270 ([wrapper]+8; 0xc3080, 0x13fbbc0):
 * its PhysicsSystem at +0x18 (the scene's, scene+0x20), its inner body ID at +0x180 (-1: none; else it stays
 * where it is: counted). Its position comes from the FPC's pose in the update itself (0xc4820). With a
 * destination (a walking slot's room entry, players/slots/pilot_teleport/apply.h): that room's zone's scene,
 * before X4's handler places the character there. */
static void vsc_fpc_rescene_at(unsigned char *fpc, unsigned char *destination) {
    unsigned char made = 0, *owner = NULL, *wrapper = NULL, *holder = NULL, *character = NULL, *now = NULL,
                  *system = NULL;
    uint32_t inner = 0;
    if (!fpc || !vsc_armed || !InterlockedCompareExchange(&vsc_active, 0, 0) ||
        !read_local(fpc + VSC_FPC_MADE, &made, 1) || !made ||
        !read_local(fpc + VSC_FPC_CHARACTER, &wrapper, 8) || !wrapper ||
        !read_local(fpc + VSC_FPC_OWNER, &owner, 8) || !owner) {
        return;
    }
    unsigned char *const zone = rc_ancestor(destination ? destination : owner, 0x6d);
    unsigned char *const scene = vsc_scene_of(zone);
    if (!read_local(wrapper + 8, &now, 8) || now == scene) {
        return;
    }
    if (!scene || !read_local(scene + VSC_SCENE_SYSTEM, &system, 8) || !system ||
        !read_local(wrapper, &holder, 8) || !holder || !read_local(holder + 8, &character, 8) || !character) {
        InterlockedIncrement64(&vsc_fpc_none);
        return;
    }
    if (!read_local(character + VSC_CV_INNER, &inner, 4) || inner != UINT32_MAX) {
        InterlockedIncrement64(&vsc_fpc_inner);
        return;
    }
    memcpy(character + VSC_CV_SYSTEM, &system, 8);
    memcpy(wrapper + 8, &scene, 8);
    InterlockedIncrement64(&vsc_fpc_moved);
}
static void vsc_fpc_rescene(unsigned char *fpc) {
    vsc_fpc_rescene_at(fpc, NULL);
}
/* The walking update's and the placement's read of g_PhysicsSceneA (mov rbx,[rip -> 0x38f0748], rsi = the FPC
 * in both functions): the scene of the FPC's character instead, A when it has none. No call, no stack:
 * resumes at the instruction after the read (test rbx,rbx). */
static unsigned vsc_fpc_frame_stub_bytes(unsigned char *p, const void *resume) {
    static const unsigned char head[] = {0x48, 0x8b, 0x9e, 0x70, 0x02,
                                         0x00, 0x00, /* mov rbx,[rsi+0x270]  the character's wrapper */
                                         0x48, 0x85, 0xdb, 0x74, 0x09, /* test rbx,rbx; jz A */
                                         0x48, 0x8b, 0x5b, 0x08, /* mov rbx,[rbx+8]      its scene */
                                         0x48, 0x85, 0xdb, 0x75, 0x0d, /* test rbx,rbx; jnz back */
                                         0x48, 0xbb}; /* A: mov rbx,&g_PhysicsSceneA */
    static const unsigned char load[] = {0x48, 0x8b, 0x1b, 0xff, 0x25,
                                         0,    0,    0,    0}; /* mov rbx,[rbx]; back: jmp [rip] */
    void *const a = X4P(VSC_SCENE_A);
    unsigned n = 0;
    memcpy(p + n, head, sizeof(head));
    n += sizeof(head);
    memcpy(p + n, &a, 8);
    n += 8;
    memcpy(p + n, load, sizeof(load));
    n += sizeof(load);
    memcpy(p + n, &resume, 8);
    n += 8;
    return n;
}
