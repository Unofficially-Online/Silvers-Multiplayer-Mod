/* Pilot native, part: X4's InputMapping multimap, walked as X4 walks it. */

/* A node of X4's InputMapping multimap, a red-black tree whose header's left is the root. */
typedef struct pnat_node {
    struct pnat_node *parent, *left, *right;
    int color, spare, key, spare2;
    void *handler;
} pnat_node;
/* The first node of key and the end of its equal range (upper), found exactly as X4's dispatchers do. */
static pnat_node *pnat_first(pnat_node *header, int key, pnat_node **upper) {
    pnat_node *x = header->left, *up = header;
    while (x) {
        if (key < x->key) {
            up = x;
            x = x->left;
        } else if (key > x->key) {
            x = x->right;
        } else {
            for (pnat_node *r = x->right; r;) {
                if (key < r->key) {
                    up = r;
                    r = r->left;
                } else {
                    r = r->right;
                }
            }
            pnat_node *low = x;
            for (pnat_node *l = x->left; l;) {
                if (l->key >= key) {
                    low = l;
                    l = l->left;
                } else {
                    l = l->right;
                }
            }
            *upper = up;
            return low;
        }
    }
    return NULL;
}
/* The in-order successor, as X4's dispatchers take it. */
static pnat_node *pnat_next(pnat_node *n) {
    if (n->right) {
        n = n->right;
        while (n->left) {
            n = n->left;
        }
        return n;
    }
    pnat_node *p = n->parent;
    while (p->left != n) {
        n = p;
        p = p->parent;
    }
    return p;
}
