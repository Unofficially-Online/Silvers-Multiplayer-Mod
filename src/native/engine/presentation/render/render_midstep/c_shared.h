/* Render midstep, part (C-owned in both builds while the kept C parts use them): the display clock's ahead
 * declaration, X4's functions the module calls (the tests put their own in) and the pins' table. */

/* ---- Declared ahead ---- */

static void
dclk_main_restore(void); /* display_clock.h: the main thread's game time and render delta back after a draw */

/* ---- State ---- */

/* X4's functions the module calls (resolved at the install; the tests put their own in). */
static struct {
    rmid_void_fn flush, begin;
    rmid_ptr_fn reset, destroy, prepass;
    rmid_draw_fn draw;
    rmid_present_fn present;
} rmid_fn;
static void rmid_resolve(void) {
    rmid_fn.flush = (rmid_void_fn)(X4P(RMID_FLUSH));
    rmid_fn.begin = (rmid_void_fn)(X4P(RMID_BEGIN));
    rmid_fn.reset = (rmid_ptr_fn)(X4P(RMID_RESET));
    rmid_fn.destroy = (rmid_ptr_fn)(X4P(RMID_DESTROY));
    rmid_fn.prepass = (rmid_ptr_fn)(X4P(RMID_PREPASS));
    rmid_fn.draw = (rmid_draw_fn)(X4P(RMID_DRAW));
    rmid_fn.present = (rmid_present_fn)(X4P(RMID_PRESENT));
}
static const struct {
    unsigned rva, size;
    const char *sha;
} rmid_pin_table[] = {
        {0x12ae880u, 0x3bu,
         "02748ba22d4c53a82384140c4ee44690a0c3212bf547da92c82865cd6b490cf3"}, /* main loop: frameInFlight, the wait, the timeout test */
        {0xfa3384u, 0x105u,
         "825536b77cc392d6778abbf78535dbb8802b35cbd6a94e0c8920e9241dd0a40f"}, /* FrameTick: publish, flip, destroy queue, release, draw, present */
        {0xef461au, 0x67u,
         "ad944ff0be6943247e98465b048a2558cb489b56d175d5c91649130f010f162c"}, /* MoveWorker: game time sync, scratch, camera pre-pass */
        {0x97a160u, 0xdeu,
         "2c9ca21614cb973bf3dbf263aeda926d5709fb084e0acc29f0930a24715b56f6"}, /* the camera pre-pass */
        {0xfa2d9bu, 0x4eu,
         "7e94f1a8acd60dadbf6d602a33878f8436c69f7ee5ab174e224cae0ab065251b"}}; /* FrameTick: Streamline's frame token */
