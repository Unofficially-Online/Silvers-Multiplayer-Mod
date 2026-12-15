/* A minimized participant must keep stepping. Keep the window state and use the
 * normal epilogue, leaving every other suspension path and the restore handler intact. */
#include "x4/graphics/minimize.h"
static int minimize_installed;

static int minimize_owned(void) {
    return !minimize_installed || !memcmp(minimize_site(), minimize_joined, sizeof(minimize_joined));
}
static int minimize_arm(void) {
    if (minimize_installed) {
        return minimize_owned();
    }
    if (!minimize_pins() ||
        !view_cas_bytes(MINIMIZE_SITE, minimize_original, minimize_joined, sizeof(minimize_joined))) {
        return 0;
    }
    minimize_installed = 1;
    return 1;
}
static int minimize_restore(void) {
    if (!minimize_installed) {
        return 1;
    }
    if (!view_cas_bytes(MINIMIZE_SITE, minimize_joined, minimize_original, sizeof(minimize_original))) {
        return 0;
    }
    minimize_installed = 0;
    return 1;
}
