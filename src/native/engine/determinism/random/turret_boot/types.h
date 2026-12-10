/* Turret boot, part: the stop reason, the X4 site and the update's type (determinism/random/turret_boot.h).
 * Both builds include it: the C module and the Rust shell. */

#define TBOOT_STOP_REASON 257u
#define TBOOT_SITE 0x4f0d7bu /* the ship update's call of the weapon-mode update */
#define TBOOT_UPDATE 0x4ef380u /* the weapon-mode update (the ship's turret manager, the turret) */
#define TBOOT_HEAD 0x4f0d71u /* the two moves before the call, pinned */
#define TBOOT_PAGE 0x1000u
typedef void (*tboot_update_fn)(void *, void *);
