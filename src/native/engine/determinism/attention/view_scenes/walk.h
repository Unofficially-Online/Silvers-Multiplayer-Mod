/* View scenes, part: the walking character's scene. */

/* ---- The walking character's scene ---- */

/* Before a walking update (players/on_foot/pilot_foot_slots.h, X4's own FPC and each walking slot's in its
 * scope): the FPC's character into the scene its player's zone answers now, when it was made in another. The
 * character is X4's JPH::CharacterVirtual behind the wrapper at FPC+0x270 ([wrapper]+8; 0xc3080, 0x13fbbc0):
 * its PhysicsSystem at +0x18 (the scene's, scene+0x20), its inner body ID at +0x180 (-1: none; else it stays
 * where it is: counted). Its position comes from the FPC's pose in the update itself (0xc4820). */
#define VSC_FPC_OWNER X4_OFF_MOVEMENT_CONTROLLER_OWNER
#define VSC_FPC_MADE 0x81u
#define VSC_FPC_CHARACTER 0x270u
#define VSC_CV_SYSTEM X4_OFF_CHARACTER_VIRTUAL_SYSTEM
#define VSC_CV_INNER X4_OFF_CHARACTER_VIRTUAL_INNER_BODY_ID
#define VSC_SCENE_SYSTEM 0x20u
static void vsc_fpc_rescene(unsigned char *fpc) {
    unsigned char made = 0, *owner = NULL, *wrapper = NULL, *holder = NULL, *character = NULL, *now = NULL,
                  *system = NULL;
    uint32_t inner = 0;
    if (!fpc || !vsc_armed || !InterlockedCompareExchange(&vsc_active, 0, 0) ||
        !read_local(fpc + VSC_FPC_MADE, &made, 1) || !made ||
        !read_local(fpc + VSC_FPC_CHARACTER, &wrapper, 8) || !wrapper ||
        !read_local(fpc + VSC_FPC_OWNER, &owner, 8) || !owner) {
        return;
    }
    unsigned char *const zone = rc_ancestor(owner, 0x6d), *const scene = vsc_scene_of(zone);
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
