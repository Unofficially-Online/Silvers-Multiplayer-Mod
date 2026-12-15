/* Estimate the next step's picture count from four complete intervals. A long wait
 * contributes at most twice its estimate. A reversal includes the signed remainder. */
static void pflook_begin(pflook_spread *s, const double turn[2]) {
    if (s->pictures) {
        if (s->pictures < s->expected) {
            InterlockedIncrement64(&pflook.early);
        }
        if (s->pictures > s->expected) {
            InterlockedIncrement64(&pflook.late);
        }
        const unsigned cap = 2 * s->expected;
        s->recent[s->at] = s->pictures < cap ? s->pictures : cap;
        s->at = (s->at + 1) % 4;
    }
    unsigned sum = 0, n = 0;
    for (unsigned i = 0; i < 4; ++i) {
        if (s->recent[i]) {
            sum += s->recent[i];
            ++n;
        }
    }
    s->expected = n ? sum / n + (sum % n != 0) : 1;
    s->pictures = 0;
    const int carry = s->left[0] != 0 || s->left[1] != 0;
    if (carry) {
        InterlockedIncrement64(&pflook.carried);
    }
    s->was_active = s->active;
    s->active = carry || turn[0] != 0 || turn[1] != 0;
    for (unsigned a = 0; a < 2; ++a) {
        if (turn[a] != 0) {
            s->left[a] += turn[a];
            s->parts[a] = s->expected;
        }
    }
}
static void pflook_picture(pflook_spread *s) {
    ++s->pictures;
    if (s->left[0] == 0 && s->left[1] == 0) {
        return;
    }
    for (unsigned a = 0; a < 2; ++a) {
        if (s->parts[a]) {
            s->left[a] = s->parts[a] == 1 ? 0.0 : s->left[a] - s->left[a] / (double)s->parts[a];
            --s->parts[a];
        }
    }
    InterlockedIncrement64(&pflook.pictures);
}
