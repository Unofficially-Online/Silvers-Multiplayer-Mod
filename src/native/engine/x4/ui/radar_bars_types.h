/* Camera::GetOffset and the read index used by this draw. */
typedef void (*rrbars_offset_fn)(void *camera, float *out, double time, void *holomap);
#ifndef X4MP_RUST_RENDER_RADAR
static int rrbars_published(unsigned *bank) {
    return sample_read(X4P(RDISP_VIEW_INDEX), bank, 4);
}
#endif
