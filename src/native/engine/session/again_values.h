/* A new world must never follow group members freed at the previous teardown. Count the script
 * values and detach the old groups once, after all memory checks pass. */
#pragma once
#include "x4/scripts/value_lists.h"
static int agv_take(char *out, size_t capacity) {
    if (agv.runs++) {
        return snprintf(out, capacity, "again_values=done detached=%u", agv.groups_detached);
    }
    if (!agv_mapped()) {
        return snprintf(out, capacity, "again_values=unmapped first=%x", (unsigned)x4_unmapped_first);
    }
    for (unsigned k = 0; k < AGV_KINDS; k++) {
        agv_count(k);
    }
    const uint32_t detached = agv_groups_check() ? agv_detach_groups() : 0u;
    int n = agv.refused ? snprintf(out, capacity, "again_values=refused why=%s detached=0", agv.refused)
                        : snprintf(out, capacity, "again_values=1 detached=%u members=%u", detached,
                                   agv.group_members);
    for (unsigned k = 0; k < AGV_KINDS && n > 0 && (size_t)n < capacity; k++) {
        n += snprintf(out + n, capacity - (size_t)n, " %s=%u:%u%s", agv_kinds[k].name, agv.listed[k],
                      agv.held[k], agv.cut[k] ? ":cut" : "");
    }
    return n;
}
