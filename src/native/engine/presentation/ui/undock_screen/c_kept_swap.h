/* Undock screen, part kept in C in both builds: our three handlers as X4 finds them in the vtable and
 * the swap of a vtable's three entries (tests call both with their own tables of function pointers). */

static const udscr_plan_fn udscr_plan_ours[3] = {udscr_plan_sits, udscr_plan_foot, udscr_plan_stands};
/* The three entries of a vtable: X4's functions out, ours in (1), or back (0). All three or none. */
static int udscr_plan_swap(void **vtable, const udscr_plan_fn *from, const udscr_plan_fn *to, int protect) {
    for (unsigned i = 0; i < 3; i++) {
        if (!pnat_swap8(vtable + 1 + i, (void *)from[i], (void *)to[i], protect)) {
            while (i-- > 0) {
                (void)pnat_swap8(vtable + 1 + i, (void *)to[i], (void *)from[i], protect);
            }
            return 0;
        }
    }
    return 1;
}
