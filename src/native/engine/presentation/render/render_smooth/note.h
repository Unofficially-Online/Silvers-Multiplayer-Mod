/* ---- Each frame ---- */

static void rsm_note(rsm_cat *c, double share, double along, double a, int still, double m, double mrad) {
    ++c->n;
    if (still) {
        ++c->still;
    }
    if (along < -0.02) {
        ++c->back;
    }
    double b = share * 16.0;
    unsigned bin = !(b > 0) ? 0 : b >= (double)RSM_BINS ? RSM_BINS : (unsigned)b;
    ++c->hist[bin];
    c->err2 += (along - a) * (along - a);
    if (share > c->share_max) {
        c->share_max = share;
    }
    if (m > c->m_max) {
        c->m_max = m;
    }
    if (mrad > c->mrad_max) {
        c->mrad_max = mrad;
    }
}
