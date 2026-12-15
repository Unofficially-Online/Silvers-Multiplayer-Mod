/* Hit claims, part: the input container. One blob per slot and tick carries every input channel,
 * a section per kind, in one canonical encoding. */

/* Any other encoding of the same sections is refused (noncanonical). */
static int input_mux_decode(const unsigned char *b, size_t n, input_sections *out, const char **why) {
    memset(out, 0, sizeof(*out));
    *why = "ok";
    if (n > INPUT_MUX_MAX) {
        *why = "too_long";
        return 0;
    }
    if (!n) {
        return 1;
    }
    if (b[0] == INPUT_KIND_PILOT) {
        if (n != PILOT_RECORD_BYTES) {
            *why = "pilot_length";
            return 0;
        }
        out->pilot = b;
        out->pilot_len = (unsigned)n;
        return 1;
    }
    if (b[0] == INPUT_KIND_ORDERS) {
        out->orders = b;
        out->orders_len = (unsigned)n;
        return 1;
    }
    if (b[0] != INPUT_MUX_TAG) {
        *why = "channel";
        return 0;
    }
    if (n < 2 || b[1] != INPUT_MUX_VERSION) {
        *why = "version";
        return 0;
    }
    unsigned last = 0, sections = 0;
    size_t at = 2;
    while (at < n) {
        if (n - at < 2) {
            *why = "truncated";
            return 0;
        }
        unsigned kind = b[at], length = b[at + 1];
        at += 2;
        if (kind <= last) {
            *why = "order";
            return 0;
        }
        if (!length || length > n - at) {
            *why = "section_length";
            return 0;
        }
        if (kind == INPUT_KIND_PILOT) {
            if (length != PILOT_RECORD_BYTES || b[at] != PILOT_RECORD_VERSION) {
                *why = "pilot_length";
                return 0;
            }
            out->pilot = b + at;
            out->pilot_len = length;
        } else if (kind == INPUT_KIND_HITS) {
            out->hits = b + at;
            out->hits_len = length;
        } else if (kind == INPUT_KIND_JOIN) {
            if (b[at] != INPUT_JOIN_VERSION) {
                *why = "join_version";
                return 0;
            }
            out->join = b + at;
            out->join_len = length;
        } else if (kind == INPUT_KIND_NAVMESH) {
            if (length != INPUT_NAVMESH_BYTES) {
                *why = "navmesh_length";
                return 0;
            }
            out->navmesh = b + at;
            out->navmesh_len = length;
        } else if (kind == INPUT_KIND_OCTREE) {
            if (length != INPUT_OCTREE_BYTES) {
                *why = "octree_length";
                return 0;
            }
            out->octree = b + at;
            out->octree_len = length;
        } else if (kind == INPUT_KIND_ORDERS) {
            if (b[at] != INPUT_KIND_ORDERS) {
                *why = "orders_channel";
                return 0;
            }
            out->orders = b + at;
            out->orders_len = length;
        } else if (kind == INPUT_KIND_STOCK) {
            if (b[at] != INPUT_STOCK_VERSION) {
                *why = "stock_version";
                return 0;
            }
            out->stock = b + at;
            out->stock_len = length;
        } else if (kind == INPUT_KIND_UI) {
            if (b[at] != INPUT_UI_VERSION) {
                *why = "ui_version";
                return 0;
            }
            out->ui = b + at;
            out->ui_len = length;
        } else if (kind == INPUT_KIND_FFI) {
            if (b[at] != INPUT_FFI_VERSION) {
                *why = "ffi_version";
                return 0;
            }
            out->ffi = b + at;
            out->ffi_len = length;
        } else if (kind == INPUT_KIND_HYBRID) {
            if (b[at] != INPUT_HYBRID_VERSION) {
                *why = "hybrid_version";
                return 0;
            }
            out->hybrid = b + at;
            out->hybrid_len = length;
        } else if (kind == INPUT_KIND_CHAT) {
            if (b[at] != INPUT_CHAT_VERSION) {
                *why = "chat_version";
                return 0;
            }
            out->chat = b + at;
            out->chat_len = length;
        } else if (kind == INPUT_KIND_SAVE) {
            if (length != INPUT_SAVE_BYTES || b[at] != INPUT_SAVE_VERSION) {
                *why = "save_length";
                return 0;
            }
            out->save = b + at;
            out->save_len = length;
        } else if (kind == INPUT_KIND_IDS) {
            if (!INPUT_IDS_OK(b + at, length)) {
                *why = "ids_length";
                return 0;
            }
            out->ids = b + at;
            out->ids_len = length;
        } else if (kind == INPUT_KIND_MAPVIEW) {
            if (!INPUT_MAPVIEW_OK(b + at, length)) {
                *why = "mapview_length";
                return 0;
            }
            out->mapview = b + at;
            out->mapview_len = length;
        } else {
            *why = "kind";
            return 0;
        }
        last = kind;
        ++sections;
        at += length;
    }
    if (!sections ||
        (sections == 1 && !out->hits && !out->navmesh && !out->octree && !out->stock && !out->ui &&
         !out->ffi && !out->hybrid && !out->join && !out->chat && !out->save && !out->mapview && !out->ids)) {
        *why = "noncanonical";
        memset(out, 0, sizeof(*out));
        return 0;
    }
    return 1;
}
static size_t input_mux_encode(const input_sections *in, unsigned char *out, size_t capacity) {
    unsigned sections = !!in->pilot_len + !!in->hits_len + !!in->orders_len + !!in->navmesh_len +
                        !!in->octree_len + !!in->stock_len + !!in->ui_len + !!in->ffi_len + !!in->hybrid_len +
                        !!in->join_len + !!in->chat_len + !!in->save_len + !!in->mapview_len + !!in->ids_len;
    if (in->pilot_len && in->pilot_len != PILOT_RECORD_BYTES) {
        return 0;
    }
    if (in->navmesh_len && in->navmesh_len != INPUT_NAVMESH_BYTES) {
        return 0;
    }
    if (in->octree_len && in->octree_len != INPUT_OCTREE_BYTES) {
        return 0;
    }
    if (in->stock_len && in->stock[0] != INPUT_STOCK_VERSION) {
        return 0;
    }
    if (in->ui_len && in->ui[0] != INPUT_UI_VERSION) {
        return 0;
    }
    if (in->ffi_len && in->ffi[0] != INPUT_FFI_VERSION) {
        return 0;
    }
    if (in->hybrid_len && in->hybrid[0] != INPUT_HYBRID_VERSION) {
        return 0;
    }
    if (in->join_len && in->join[0] != INPUT_JOIN_VERSION) {
        return 0;
    }
    if (in->chat_len && in->chat[0] != INPUT_CHAT_VERSION) {
        return 0;
    }
    if (in->save_len && (in->save_len != INPUT_SAVE_BYTES || in->save[0] != INPUT_SAVE_VERSION)) {
        return 0;
    }
    if (in->ids_len && !INPUT_IDS_OK(in->ids, in->ids_len)) {
        return 0;
    }
    if (in->mapview_len && !INPUT_MAPVIEW_OK(in->mapview, in->mapview_len)) {
        return 0;
    }
    if (!sections) {
        return 0;
    }
    if (sections == 1 && !in->hits_len && !in->navmesh_len && !in->octree_len && !in->stock_len &&
        !in->ui_len && !in->ffi_len && !in->hybrid_len && !in->join_len && !in->chat_len && !in->save_len &&
        !in->mapview_len && !in->ids_len) {
        const unsigned char *p = in->pilot_len ? in->pilot : in->orders;
        unsigned length = in->pilot_len ? in->pilot_len : in->orders_len;
        if (length > capacity || length > INPUT_MUX_MAX) {
            return 0;
        }
        memcpy(out, p, length);
        return length;
    }
    size_t at = 2;
    const unsigned char *parts[14] = {in->pilot,   in->chat,   in->hits,   in->ids,    in->join,
                                      in->navmesh, in->octree, in->orders, in->stock,  in->ui,
                                      in->save,    in->ffi,    in->hybrid, in->mapview};
    const unsigned lengths[14] = {in->pilot_len,  in->chat_len,    in->hits_len,   in->ids_len,
                                  in->join_len,   in->navmesh_len, in->octree_len, in->orders_len,
                                  in->stock_len,  in->ui_len,      in->save_len,   in->ffi_len,
                                  in->hybrid_len, in->mapview_len},
                   kinds[14] = {INPUT_KIND_PILOT,  INPUT_KIND_CHAT,    INPUT_KIND_HITS,   INPUT_KIND_IDS,
                                INPUT_KIND_JOIN,   INPUT_KIND_NAVMESH, INPUT_KIND_OCTREE, INPUT_KIND_ORDERS,
                                INPUT_KIND_STOCK,  INPUT_KIND_UI,      INPUT_KIND_SAVE,   INPUT_KIND_FFI,
                                INPUT_KIND_HYBRID, INPUT_KIND_MAPVIEW};
    if (capacity < 2) {
        return 0;
    }
    out[0] = INPUT_MUX_TAG;
    out[1] = INPUT_MUX_VERSION;
    for (unsigned i = 0; i < 14; i++) {
        if (!lengths[i]) {
            continue;
        }
        if (lengths[i] > 255 || at + 2 + lengths[i] > capacity || at + 2 + lengths[i] > INPUT_MUX_MAX) {
            return 0;
        }
        out[at] = (unsigned char)kinds[i];
        out[at + 1] = (unsigned char)lengths[i];
        memcpy(out + at + 2, parts[i], lengths[i]);
        at += 2 + lengths[i];
    }
    return at;
}
