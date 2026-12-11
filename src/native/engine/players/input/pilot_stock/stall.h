/* Pilot stock, part: the stall mark (it moves to Rust; SETA's armed flag is declared in c_shared.h for both
 * builds: the Rust build reads it through its import). */

static int pstk_focused(void); /* the parts below call it before focus_keys.h defines it */

/* ---- The stall mark ---- */

/* TOGGLE_SETA_MODE (0xe1) is refused for every slot unless SETA for every player is armed (session/seta.h):
 * one player's SETA would set the speed of everybody's game (seta_armed: c_shared.h). */
/* The stall mark (PSTK_FLAG_HITCH): the wall time of this client's last capture and of its last save (a save
 * holds every client's step on purpose, session/join/join.h). */
static ULONGLONG pstk_capture_ms, pstk_hold_ms;
static volatile LONG64 pstk_hitches;
/* The stall mark of a capture at wall time now (SETA armed): PSTK_HITCH_MS or more since this client's last
 * capture, no save of its own between; the capture's time noted. */
static unsigned char pstk_hitch_mark(ULONGLONG now) {
    const int hitch = seta_armed && pstk_capture_ms && now - pstk_capture_ms >= PSTK_HITCH_MS &&
                      pstk_hold_ms < pstk_capture_ms;
    pstk_capture_ms = now;
    if (hitch) {
        InterlockedIncrement64(&pstk_hitches);
    }
    return hitch ? (unsigned char)PSTK_FLAG_HITCH : 0u;
}
