/* UI construct, part: every function this module calls or mirrors, as pinned; the state. */

/* ---- The pins ---- */

#include "presentation/ui/menus/ui_construct/c_shared.h" /* the pin table (C-owned: tests read it) */

/* ---- State ---- */

/* X4's functions: bound at arming on the UI thread. */
static uicons_fns uicons_fn;
/* The capture's loadout arrays, handed to X4's converter: the UI thread. */
static uicons_macro1 uicons_cap_macro[4][UIBUILD_ARRAY_MAX];
static uicons_group1 uicons_cap_group[2][UIBUILD_ARRAY_MAX];
static uibuild_ammo uicons_cap_ammo[2][UIBUILD_ARRAY_MAX];
static uibuild_software uicons_cap_software[UIBUILD_ARRAY_MAX];
/* The apply's decoded plan and the arena its strings and loadouts live in: the frame thread. */
static __attribute__((aligned(16))) unsigned char uicons_arena[0x800000];
static unsigned uicons_arena_used;
static uicons_plan uicons_rx_plan;
/* The source sequence the commit hands to X4, in X4's entry and vector layouts: the frame thread. */
static __attribute__((aligned(16))) unsigned char uicons_source[UICONS_ENTRIES_CAP][UICONS_ENTRY_SIZE];
static void *uicons_source_ptrs[UICONS_ENTRIES_CAP];
static uint64_t uicons_source_bookmarks[UICONS_ENTRIES_CAP];
static __attribute__((aligned(16))) unsigned char uicons_sequence[UICONS_SEQUENCE_SIZE];
/* The construction ID counter's window: the UI thread, at a UI move and the probe's frame (its switch,
 * uicons_cid_on, is ui_build's state: ui_build/state.h or ui_build's Rust). */
static int uicons_cid_window;
static uint64_t uicons_cid_canon;
