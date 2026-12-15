/* Pilot walk camera, types: X4's camera chain as the module reads it and the pins it checks, shared by the C
 * module and its Rust shell (players/camera/pilot_walk_camera.h) and by the tests. Needs the gate's types.
 * History: docs/native/history/pilot_walk_camera.md */

#ifndef LOCKSTEP_PILOT_WALK_CAMERA_TYPES_H
#define LOCKSTEP_PILOT_WALK_CAMERA_TYPES_H

/* ---- X4's camera chain ---- */

#define PWCAM_LOCAL X4_OFF_CAMERA_OFFSET /* position and three rotation rows */
#define PWCAM_CHAIN 0x20u /* Camera: its movement controller chain */
#define PWCAM_NEXT 0x80u /* a controller: the next link (9828a0) */
/* the walk's bound: a loop guard (X4's seated chain: 2 links, plus a shake per effect) */
#define PWCAM_LINKS 64u
#define PWCAM_UIANCHOR_VTABLE 0x2b34cb0u /* U::UIAnchorCameraMovementController (class 0xc) */
#define PWCAM_HEAD_VTABLE 0x2bae898u /* U::CockpitHeadCameraMovementController (class 7) */
/* U::ShakingCameraMovementController: an effect's shake (made at 0xd651b9) */
#define PWCAM_SHAKE_VTABLE 0x2bae680u
#define PWCAM_SHAKE_ISA 0x977b20u /* its IsOfClass */
#define PWCAM_ISA_SLOT 3u /* vtable +0x18: IsOfClass */
#define PWCAM_POSE_SLOT 6u /* vtable +0x30: the pose (CameraMovementController 986a10) */
#define PWCAM_POSE_FN 0x986a10u
#define PWCAM_FINISHED_SLOT 54u /* vtable +0x1b0: over at the frame's time (the render's test, 0x983186) */
#define PWCAM_SHAKE_FINISHED 0x977bf0u /* the shake's: its curve (+0x98) at TLS+0x300 */
#define PWCAM_NEVER 0xb38c0u /* the head's and the UI anchor's: xor al,al / ret */
#define PWCAM_DETACH 0x675f50u /* a link off (its owner told), freed with free=1; returns its next */
#define PWCAM_AGE_LINKS 4096u /* the ageing walk's bound: a loop guard */
static const struct {
    unsigned rva, size;
    const char *sha;
} pwcam_pin_table[] = {
        {0x97a300u, 0x1d0u,
         "917a4cccca3ee8fb79c3b118ecfa6c2741423b2c097b21402f420f56abe5729e"}, /* Camera::GetOffset: the chain's test */
        {0x97c140u, 0x1f4u,
         "94efbaaf5b7548c876d7e17596cca2682403186e105f242bd7c4e2a7e8974089"}, /* the camera's zoom */
        {0x9828a0u, 0x70u,
         "651d156fc90ec1c2f7ca9880b980ef0f3406571dc7f4de6a023d20c9d0632272"}, /* a link unlinked (+0x20, +0x80) */
        {0xd89840u, 0x7fu,
         "468d2289030d02b2d7eab8859fc95d1da1540840de540623458f6eee266d4f07"}, /* the class 7 link at a PlayerController's end */
        {0x70eaa0u, 0x6au,
         "aa7e69d816c8b34b9f316a55e55d612ff848e6e999ab36bcfd31413e97697d6d"}, /* an AnimationCameraController on the chain */
        {0xd7d2e0u, 0x84u,
         "bb97323466584f509d5a158283f79a6a71e421b05b9a6593f1ac88ea64d7c5be"}, /* seated: a control position or class 6 */
        {0x6f7d90u, 0x1bu,
         "74b3c12ed261ee88a9028dd909f60194012cea9f2291e921e726f2e1758d662a"}, /* class 0xc's IsOfClass */
        {0x9778e0u, 0x1bu,
         "df61489cf196cab0497d8707664da8785fd601151084783f7fdd187f75b444c1"}, /* class 7's IsOfClass */
        {0xd83220u, 0xfdu,
         "53a8b16b72bb867d2eb6a54d59ea18a15bd1c623533de2237c6418a550c10582"}, /* a seated head: +0x590, then the chain */
        {0x574ef0u, 0x374u,
         "53298edf586526542c5be1645cf4d32b60fa9f25a6c08adc5f8726180f4612f2"}, /* the HUD scene: the seat's anchor */
        {PWCAM_SHAKE_ISA, 0x1bu,
         "6aac676a9db96e40818779b388e21a2e868c7af92042ac5431ec42acdb0106a1"}, /* the shake's IsOfClass */
        {0x983160u, 0x90u,
         "836356ec10902976037a4402f802f874550010331b092157fc964c0b7223c9db"}, /* the render: finished links off */
        {PWCAM_SHAKE_FINISHED, 0x31u,
         "18eb296b3f5dd510b23acaea0d13fc7802954915caa388dd8cbd16b89a3bd950"}, /* the shake: over? */
        {PWCAM_DETACH, 0x40u,
         "2b59b63ab1e14d481156a4b77b64e4dfc3a5168e2a1fa91e553393fa31f2e39a"}}; /* a link off and freed */
#define PWCAM_PIN_COUNT (sizeof(pwcam_pin_table) / sizeof(*pwcam_pin_table))
typedef void *(*pwcam_detach_fn)(void *link, unsigned char free);

#endif
