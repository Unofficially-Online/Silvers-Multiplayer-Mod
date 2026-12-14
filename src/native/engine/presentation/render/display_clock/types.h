/* Display clock, part: the named draws' sites and X4's words, the effect draw slot's numbers and users, the
 * function types (fx_clock and the tests read them; both builds). */

/* ---- Named draws and their sites ---- */

#define DCLK_GLOW_VT 0x2b32718u /* XGfx::GlowRenderParam */
#define DCLK_GLOW_SLOT 6u
#define DCLK_GLOW_FN 0xf54980u
enum {
    DCLK_EFFECT,
    DCLK_GLOW,
    DCLK_SITES
};
/* int: the half of the render lists the main thread draws (slot 10 writes the other) */
#define DCLK_LIST_INDEX 0x6b66280u
#define DCLK_RENDER_DELTA 0x6adfb88u /* float g_RenderRealDelta */
/* BeginThreadedRenderFrame's call of SyncThreadGameTime (after it set the render delta) */
#define DCLK_SYNC_SITE 0xfa2404u
#define DCLK_SYNC_FN 0x14b8e20u /* TimerBase::SyncThreadGameTime */
typedef void *(*dclk_glow_fn)(void *self, void *out, double t);

/* ---- The effect draw slot (shared with diagnostics/watches/fx_clock.h) ---- */

#define FXC_EFFECT_VT 0x2c39778u /* U::EffectObject */
#define FXC_DRAW_SLOT 693u /* U::EffectObject's draw */
#define FXC_DRAW_FN 0xd79d40u
/* X4's draw. */
typedef void (*fxc_draw_fn)(void *self, uint64_t a2, uint64_t a3, float a4, float a5, uint64_t a6);
#define FXC_DRAW_USER_FX 1u
#define FXC_DRAW_USER_CLOCK 2u
