/* The main and UI threads mark different stages of the same tick without a lock.
 * The UI reads and clears the histograms. Tests can override the performance counter. */
static const char *const itime_names[ITIME_SPANS] = {"period",       "keys_capture", "mouse_capture",
                                                     "capture_send", "send_permit",  "permit_start",
                                                     "start_apply",  "all"};

static itime_row itime_rows[ITIME_RING];
static uint16_t itime_bins[ITIME_SPANS][ITIME_BINS];
static uint32_t itime_counts[ITIME_SPANS];
static int64_t itime_start_at, itime_frequency;
static int64_t itime_now_override; /* tests */
