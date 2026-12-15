/* The platform fixture runs the real stub. Check session modes, sampling and refusal here. */
#include "x4/talk_look/test_site.h"

static void test_talk_look(void) {
    unsigned char *code = test_tlook_make_stub();
    const float *saved_empty = tlook_empty;
    unsigned char *const volatile *saved_universe = tlook_universe;
    const int saved_mode = tlook_mode, saved_rows = tlook_rows_on;
    const uint64_t issued = stats.issued;
    tlook_calls = tlook_npc = tlook_empties = tlook_held = tlook_first = tlook_last = 0;
    tlook_row_seq = 0;
    tlook_row_tick = 0;
    tlook_row_fpc = NULL;
    tlook_rows_on = 1;
    test_tlook_boxes(code);
    assert(tlook_row_seq == 4); /* 4415 (first), 4420, 4425, 4430 once; 4426 not */
    {
        char row[400];
        uint64_t next = 0;
        assert(tlook_row_text(0, row, sizeof(row), &next) && next == 1 &&
               strstr(row, "seq=0 tick=4415 slot=1 npc=8000000000000047 at=-1.500000,0.020000,-12.600000 "));
        assert(strstr(
                row, " x4=0.100000,0.850000,0.100000,0.020000,0.930000,-0.010000 empty=0 used=on yaw=0.649"));
        assert(tlook_row_text(2, row, sizeof(row), &next) && strstr(row, "tick=4425 ") &&
               strstr(row, " empty=1 used=x4 "));
        assert(!tlook_row_text(4, row, sizeof(row), &next));
        assert(tlook_status(row, sizeof(row)) &&
               strstr(row, " calls=6 npc=6 empty=2 held=4 first=4415 last=4430 rows=4 "));
    }
    /* arming refuses another mode and a late call */
    {
        const int installed = tlook_installed;
        tlook_installed = 0;
        assert(!tlook_arm(3) && !strcmp(tlook_why, "mode"));
        stats.issued = 5;
        assert(!tlook_arm(TLOOK_ON) && !strcmp(tlook_why, "late"));
        tlook_installed = installed;
        tlook_why = "-";
    }
    tlook_empty = saved_empty;
    tlook_universe = saved_universe;
    tlook_mode = saved_mode;
    tlook_rows_on = saved_rows;
    stats.issued = issued;
    tlook_calls = tlook_npc = tlook_empties = tlook_held = tlook_first = tlook_last = 0;
    tlook_row_seq = 0;
    tlook_row_tick = 0;
    tlook_row_fpc = NULL;
    VirtualFree(code, 0, MEM_RELEASE);
    puts("talk look: standing box, observation, empty target, sample rows and arming PASS");
}
