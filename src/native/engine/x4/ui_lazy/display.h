/* Map and radar presentation routines in the reference image, in the coordinates returned by X4R.
 * The image test checks both ends of each range against the running build's exception directory. */
static const struct {
    uint32_t start, size;
} ul_display_ranges[] = {
        {0xdcc0d0u, 0x72dau}, /* draw, including budget rows */
        {0xdb8580u, 0x5e63u}, /* map and plot placement update */
        {0xdc3a00u, 0x53b5u}, /* map and radar trade filter */
        {0xe1be30u, 0x1e9u},  /* object filter */
        {0xde21b0u, 0xc77u},  /* trade lookups */
};
#define UL_DISPLAY_RANGES (sizeof(ul_display_ranges) / sizeof(*ul_display_ranges))
