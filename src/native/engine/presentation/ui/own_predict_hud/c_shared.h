/* Own predict HUD, part: C-owned state the module shares with players/slots/pilot_present/entries.h,
 * which declares and writes it first (its UI entry). Included by own_predict_hud.h, and by
 * own_predict_hud/rust.h when the module is Rust (Rust reads and writes it by import). */

static int ophud_in_ui; /* inside a UI entry that closes the scope at its return */
