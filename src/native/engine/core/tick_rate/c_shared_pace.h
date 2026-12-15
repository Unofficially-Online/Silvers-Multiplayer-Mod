/* The shared gate.pace_status() counters for the PACE row every 600 steps. */
static int pace_status(char *out, size_t capacity) {
    const int n = snprintf(
            out, capacity,
            "pace=%d hz=%u holds=%llu held_us=%llu slips=%llu slipped_us=%llu rebases=%llu "
            "debt_from=%llu debt_to=%llu debt_on=%d debt_open_us=%llu debt_made=%llu debt_steps=%llu "
            "debt_paid_us=%llu debt_dropped=%llu",
            gate_tick_pace, gate_tick_hz, (unsigned long long)gate_pace.holds,
            (unsigned long long)gate_pace_sum_us, (unsigned long long)gate_pace.slips,
            (unsigned long long)ft_us_count(gate_pace.slipped), (unsigned long long)gate_pace.rebases,
            (unsigned long long)gate_pace_debt_from, (unsigned long long)gate_pace_debt_to, gate_pace.debt_on,
            (unsigned long long)ft_us_count(gate_pace.debt), (unsigned long long)gate_pace.debt_made,
            (unsigned long long)gate_pace.debt_steps, (unsigned long long)ft_us_count(gate_pace.debt_paid),
            (unsigned long long)gate_pace.debt_dropped);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
