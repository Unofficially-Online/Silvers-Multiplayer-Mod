#include "x4/physics/shape_direct.h"

static volatile LONG sorder_direct_env;
static int sorder_direct_allowed(void) {
    LONG v = InterlockedCompareExchange(&sorder_direct_env, 0, 0);
    if (!v) {
        char text[8];
        const DWORD n = GetEnvironmentVariableA("X4LAN_SHAPE_DIRECT", text, sizeof(text));
        v = n == 1 && text[0] == '0' ? 2 : 1;
        InterlockedExchange(&sorder_direct_env, v);
    }
    return v == 1;
}
