/* Player settings, part: the world, read only: X4's player, a faction's slot, a slot's fields
 * live or canonical, the ware vector, strings, theme IDs and logos. */

/* ---- The world, read only ---- */

/* X4's player object, or NULL. */
static unsigned char *pss_player(void) {
    return pnat_player();
}
/* A pointer stored at at. */
static void *pss_load_ptr(const unsigned char *at) {
    void *p = NULL;
    memcpy(&p, at, 8);
    return p;
}
/* X4's player faction as the simulation knows it, also while a faction scope or the view has swapped
 * g_PlayerFaction. */
static void *pss_true_player_faction(void) {
    if (fpres_open) {
        return fpres_canonical; /* the presentation holds the slot's own faction in its place */
    }
    if (fpres_sim_slot) {
        return fpres_sim_saved; /* and so does the update of a container of a slot's own faction */
    }
    if (uitrade_scope_open) {
        return uitrade_scope_saved;
    }
    if (uifac_view_open) {
        return uifac_view_saved;
    }
    return *uitrade_player_faction();
}
/* faction is X4's player faction for a reader: g_PlayerFaction, X4's own test; or, while a scope holds a
 * slot's values and the faction scope or the view may have swapped g_PlayerFaction, the true player
 * faction. */
static int pss_is_player(void *faction) {
    return faction == *uitrade_player_faction() || (pss_swap_slot && faction == pss_true_player_faction());
}
/* Slot k (2..N) whose table answers for `faction`, or 0. */
static unsigned pss_slot_of(void *faction) {
    if (!faction) {
        return 0;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (pss_slots[k].used && pss_slots[k].faction == faction) {
            return k;
        }
    }
    return 0;
}
/* Slot k's bytes of a region as they are now: the canonical player's field while slot k's scope holds it,
 * else its table. */
static const unsigned char *pss_live(unsigned k, unsigned at) {
    if (pss_swap_slot == k && pss_swap_player) {
        for (unsigned r = 0; r < PSS_REGIONS; r++) {
            if (at >= pss_regions[r].at && at < pss_regions[r].at + pss_regions[r].size) {
                return pss_swap_player + pss_regions[r].offset + (at - pss_regions[r].at);
            }
        }
    }
    return pss_slots[k].values + at;
}
/* X4's player's own bytes (saved while a scope holds slot k's), NULL without a player. */
static const unsigned char *pss_canonical(unsigned at) {
    if (pss_swap_slot && pss_swap_player) {
        return pss_saved + at;
    }
    unsigned char *p = pss_player();
    if (!p) {
        return NULL;
    }
    for (unsigned r = 0; r < PSS_REGIONS; r++) {
        if (at >= pss_regions[r].at && at < pss_regions[r].at + pss_regions[r].size) {
            return p + pss_regions[r].offset + (at - pss_regions[r].at);
        }
    }
    return NULL;
}
/* A vector of pointers with inline_cap inline holds v. Its data at +0 or inline, its capacity at cap_at, its
 * size at size_at. */
static int pss_vec_has(const unsigned char *vec, unsigned inline_cap, unsigned cap_at, unsigned size_at,
                       const void *v) {
    uint64_t cap = 0, size = 0;
    memcpy(&cap, vec + cap_at, 8);
    memcpy(&size, vec + size_at, 8);
    const unsigned char *data = cap == inline_cap ? vec : (const unsigned char *)pss_load_ptr(vec);
    for (uint64_t i = 0; i < size && data; i++) {
        if (pss_load_ptr(data + 8 * i) == v) {
            return 1;
        }
    }
    return 0;
}
/* The illegal wares vector's size. */
static uint64_t pss_vec_size(const unsigned char *vec) {
    uint64_t size = 0;
    memcpy(&size, vec + 0x28, 8);
    return size;
}
/* A std::string (MSVC: 16 inline, size +0x10, capacity +0x18): up to cap-1 bytes, 1, or 0 when unreadable. */
static int pss_string(const unsigned char *s, char *out, size_t cap) {
    uint64_t size = 0, capacity = 0;
    const unsigned char *data = s;
    out[0] = 0;
    if (!s || !read_local(s + 0x10, &size, 8) || !read_local(s + 0x18, &capacity, 8)) {
        return 0;
    }
    if (capacity >= 16 && !read_local(s, &data, 8)) {
        return 0;
    }
    size_t n = size < cap - 1 ? (size_t)size : cap - 1;
    if (n && (!data || !read_local(data, out, n))) {
        out[0] = 0;
        return 0;
    }
    out[n] = 0;
    return 1;
}
/* FNV-1a 32 of a string: the receipt's short form of an ID. */
static uint32_t pss_fnv32(const char *s) {
    uint32_t h = 0x811c9dc5u;
    for (; *s; s++) {
        h ^= (unsigned char)*s;
        h *= 0x01000193u;
    }
    return h;
}
/* A theme's ID ("" none). */
static void pss_theme_id(const unsigned char *theme, char *out, size_t cap) {
    out[0] = 0;
    if (theme) {
        pss_string(theme + PSS_THEME_ID, out, cap);
    }
}
/* A faction's logo file ("" none or unreadable) and whether it is personal. */
static void pss_logo(void *faction, char *out, size_t cap, unsigned *personal) {
    unsigned char *data = NULL, flag = 0;
    out[0] = 0;
    *personal = 0;
    if (!faction || !read_local((unsigned char *)faction + PSS_FACTION_DATA, &data, 8) || !data) {
        return;
    }
    pss_string(data + PSS_LOGO_FILE, out, cap);
    if (read_local(data + PSS_LOGO_PERSONAL, &flag, 1)) {
        *personal = flag != 0;
    }
}
