/* players/slots/pilot_transit: the stop reason, X4's code and its pins, the C prototypes of X4's functions
 * (both builds: the tests and the kept C part read them). */

#define PTRAN_STOP_REASON 236u
/* the gate pass 0x5ce690: call 0x9f7b30 for the cockpit effect's player test */
#define PTRAN_GATE_SITE 0x5cefd4u
#define PTRAN_PLAYER_SHIP 0x9f7b30u /* X4's player's controlled ship (out pointer in rdx) */
#define PTRAN_EXTERNAL 0x9fc0e0u /* IsExternalViewActive: the player camera's mode +0x868 */
#define PTRAN_CONTROLLED 0x55b150u /* an entity's controlled ship (entity, out) */
#define PTRAN_COCKPIT 0x7cf7c0u /* a ship's cockpit (+0x410, class 0x19 / 0x10) (ship, out) */
#define PTRAN_GATE_FX 0x3ca1b0u /* the cockpit gate effect: cpfx_gate_01 into the cockpit */
#define PTRAN_UNIVERSE 0x3d198f8u
#define PTRAN_PLAYER 0x230u
#define PTRAN_PAGE 0x1000u
#define PTRAN_DEPTH 8u
static const struct {
    unsigned rva, size;
    const char *sha;
} ptran_pin_table[] = {
        {0x5cefc8u, 0x70u,
         "e14dc90606b6db73699cc7cc7187eeb0e59f396629155dba1baedb94c65ae3c0"}, /* the test's block, X4's call */
        {PTRAN_PLAYER_SHIP, 0x4au, "a326300841510371857652ce770f7e03d945864f24c191947e14b5871b340a74"},
        {PTRAN_EXTERNAL, 0x26u, "ed70c0f5555909c41f494954270197fcbd76dd039eb11ccb77dab5e4ad317931"},
        {PTRAN_CONTROLLED, 0x111u, "dd70be4494461ad9d35c55a1a413f1cdfc5c7bdd348974df2928f4853a1d2522"},
        {PTRAN_COCKPIT, 0x75u, "6252c759309065569caed6fbf541bb9ea8dccd2146370adab9cf48e2f49baa0d"},
        {PTRAN_GATE_FX, 0x420u, "a869e32f0bc54fa7a74b617b8ddee5332694bf3ca99849c8060f6c5ae689e37c"}};
#define PTRAN_PIN_COUNT (sizeof(ptran_pin_table) / sizeof(*ptran_pin_table))
/* 0x9f7b30 (rcx unused, out), 0x55b150 / 0x7cf7c0 (object, out) */
typedef void **(*ptran_out_fn)(void *, void **);
typedef unsigned char (*ptran_external_fn)(void);
typedef void (*ptran_fx_fn)(void *);
