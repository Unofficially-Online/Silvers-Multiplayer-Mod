/* Quiet cells, part: two test hooks whose types the Rust shell cannot spell (C data in both builds; the Rust
 * module reads them through imports). */
static CRITICAL_SECTION *qc_list_lock_test; /* tests only: in place of 0x3946a30 */
static const float *const *qc_radii_test; /* tests only: in place of the radii table's {begin, end} */
