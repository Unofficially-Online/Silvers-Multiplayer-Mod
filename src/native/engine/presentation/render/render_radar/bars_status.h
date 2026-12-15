static const char *rrbars_mode_name(LONG mode) {
    return mode == RRBARS_DRAWN ? "drawn" : mode == RRBARS_OBSERVE ? "observe" : "off";
}
static int rrbars_status(char *out, size_t capacity) {
    const int n = snprintf(out, capacity,
                           "mode=%s armed=%d installed=%d intact=%d stage=%s "
                           "calls=%llu radar=%llu matched=%llu replaced=%llu unfinite=%llu "
                           "rot_mrad=%.3f/%.3f view_mrad=%.3f/%.3f turned=%llu/%.3f still=%llu/%.3f "
                           "dt_m=%.4g/%.4g last=%.3f@%.3f failures=%lld restored=%d",
                           rrbars_mode_name(rrbars.installed ? rrbars.mode : rrbars.pending), rrbars.armed,
                           rrbars.installed, rrbars.intact, rrbars.stage, (unsigned long long)rrbars.calls,
                           (unsigned long long)rrbars.radar, (unsigned long long)rrbars.matched,
                           (unsigned long long)rrbars.replaced, (unsigned long long)rrbars.unfinite,
                           rdisp_mean(&rrbars.rot) * 1000.0, rrbars.rot_max * 1000.0,
                           (rrbars.view_turned.sum + rrbars.view_still.sum) /
                                   (double)(rrbars.view_turned.n + rrbars.view_still.n
                                                    ? rrbars.view_turned.n + rrbars.view_still.n
                                                    : 1) *
                                   1000.0,
                           rrbars.view_max * 1000.0, (unsigned long long)rrbars.view_turned.n,
                           rdisp_mean(&rrbars.view_turned) * 1000.0, (unsigned long long)rrbars.view_still.n,
                           rdisp_mean(&rrbars.view_still) * 1000.0, rdisp_mean(&rrbars.dt), rrbars.dt_max,
                           rrbars.view_last * 1000.0, rrbars.turn_last * 1000.0, (long long)rrbars.failures,
                           rrbars.restored);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
