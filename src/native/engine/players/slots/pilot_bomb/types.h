/* Pilot bomb, types: X4's facts, the pins and the classes, shared by the C module, its kept C part and its
 * Rust shell (players/slots/pilot_bomb.h). */

#define PBOMB_STOP_REASON 258u
#define PBOMB_LAUNCHER_VTABLE 0x2b5fce8u   /* U::BombLauncher */
#define PBOMB_MOVE_SLOT 674u                /* Move */
#define PBOMB_MOVE 0x849440u /* BombLauncher::Move: Weapon::Move, then the secondary trigger's detonation */
/* U::PlayerBombLauncherShootController (PFIRE_PLAYER_BOMB_VTABLE) */
#define PBOMB_CONTROLLER_VTABLE 0x2b7d2c8u
#define PBOMB_SHOOT_SLOT 14u
#define PBOMB_SHOOT 0x7e5c20u /* its slot 14: shoot when 0x38f072e or 0x38f072f is set */
#define PBOMB_TARGET 0x7eadc0u /* its slot 17: the component of the universe's player's camera pick */
/* BombLauncher slot 998: the throw, the bomb list, the pick's point and vector */
#define PBOMB_THROW 0x849620u
#define PBOMB_FIRE_KEYS 0x38f072eu /* the primary trigger's key states (0x7eb145) */
#define PBOMB_FIRE_AXES 0x38f072fu /* its axes (0x7eb198) */
#define PBOMB_FIRE2_KEYS 0x38f0730u /* the secondary trigger's key states (0x7eb0dd) */
#define PBOMB_FIRE2_AXES 0x38f0731u /* its axes (0x7eb182) */
#define PBOMB_UNIVERSE 0x3d198f8u /* g_Universe: +0x230 X4's player */
#define PBOMB_PLAYER 0x230u
#define PBOMB_PICK 0x6c60u /* the player's camera pick (0x40 bytes) */
#define PBOMB_PICK_BYTES 0x40u
#define PBOMB_CURSOR_PICK 0x6be0u /* the cursor ray's pick (717ed0's raycast), the same layout */
#define PBOMB_SOFT_TARGET 0x6dd0u /* the player's soft target (UniverseID) */
#define PBOMB_PICK_VECTOR 0x10u
#define PBOMB_PICK_DISTANCE 0x20u /* float, < 0: no pick */
#define PBOMB_PICK_COMPONENT 0x28u
#define PBOMB_ID 0x08u /* a component's UniverseID */
#define PBOMB_CONTROLLER 0x318u /* a weapon's shoot controller */
static const struct {
    unsigned rva, size;
    const char *sha;
} pbomb_pins_list[] = {
        {PBOMB_MOVE, 0x4cu, "5e27cca281f8aa5afe489cd958f8a89ef53bcd4f3b8ae43a937d2a42410db9c5"},
        {PBOMB_SHOOT, 0x18u, "be415ce81d50bdddd06f5056a5df3e080250823ddda57a8cd23f5da5b6427a82"},
        {PBOMB_TARGET, 0x2afu, "6f69d493e65bb6fff7f3aae35a372354c47d85a85c7bf2b104545a33001a8d3f"},
        {PBOMB_THROW, 0x8d3u, "ba10a1ddba070332f5084397da97d9c8605e2da64e8fb1d87a7d1de94f0ae039"}};
#define PBOMB_PIN_COUNT (sizeof(pbomb_pins_list) / sizeof(*pbomb_pins_list))
typedef void (*pbomb_move_fn)(void *, void *, void *, void *);
enum {
    PBOMB_CLASS_NONE = 0,
    PBOMB_CLASS_PLAYER = 1,
    PBOMB_CLASS_MINDLESS = 2,
    PBOMB_CLASS_OTHER = 3,
    PBOMB_CLASSES = 4
};
