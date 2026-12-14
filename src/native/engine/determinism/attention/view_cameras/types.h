/* View cameras, part: the numbers and types tests and neighbours use (outside the Rust switch). */

#define VCAM_MAX 8u
#define VCAM_PAGE 0x2000u /* the stand-ins on the view page, 0x1000 apart */
#define VCAM_SIZE 0x940u /* a camera object (the shot allocates 0x940) */
#define VCAM_VTABLE 0x2bae0b8u /* the cutscene camera's vtable; the implementations call slot 1 only */
#define VCAM_SLOT1 X4_RVA_STUB_RETURN_TRUE /* mov al,1; ret */
/* the cutscene manager; +0x30 the list of the simulation's cutscenes */
#define VCAM_MANAGER X4_RVA_CUTSCENE_MANAGER_INSTANCE
#define VCAM_MAP X4_RVA_UNIVERSE_ID_MAP
#define VCAM_FIND X4_RVA_UNIVERSE_ID_MAP_FIND
#define VCAM_SITE_END 0x10d5f5bu /* the shot's end: SetAttention(target, 1), the shot in rbx */
#define VCAM_SITE_SHOT 0x10d831au /* a camera shot's update after it made its camera, the shot in r14 */
/* CameraAnimated::vfunc2 0x10e22f0's SetAttention after it made its camera, the shot in r14 */
#define VCAM_SITE_ANIMATED 0x10e2b00u
#define VCAM_ANIMATED_FN 0x10e22f0u
#define VCAM_ANIMATED_SIZE 0x810u /* the update up to the site */
#define VCAM_ANIMATED_SHA "62907da00550d0986a38f9b9e6413dc90483641dfa1727ad349b219f42aa9702"
#define VCAM_LIST_MAX 256u

typedef void *(*vcam_find_fn)(void *, uint64_t, int);
/* A noted shot: written by vcam_note on X4's shot thread, read by the latch. */
typedef struct {
    unsigned char *shot, *cutscene;
    uint64_t id, target;
    int cutscene_id;
    unsigned char used, ended, shown;
} vcam_t;
