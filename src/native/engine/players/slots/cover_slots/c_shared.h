/* Cover slots, shared C part (C in both builds: at its place in state.h, at the top of the Rust build's
 * rust.h): X4's function table and the arming state the kept C part writes and the Rust module reads through
 * imports. */

static pcov_fns pcov_fn; /* X4's at the arming; tests set their own */
static unsigned char
        *pcov_base; /* the image, or a test region (the notice's owner and data, the singleton) */
static void
        *pcov_coverable_fn; /* Controllable slot 723 as X4 has it (the readers answer for P_k only then) */
static int pcov_armed, pcov_installed, pcov_pins_checked;
static const char *pcov_why = "-";
static unsigned char *pcov_page;
static unsigned char pcov_patched[PCOV_READS][5], pcov_on[PCOV_READS];
static void *pcov_original[PCOV_READS]; /* the trampolines (X4's functions); tests set their own */
