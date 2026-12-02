/* The relay's sync view (NGSYNC|1, tools/dev/native_gate_relay.py --sync-status; docs/NETPLAY.md "Sync view"):
 * once a second the relay tells every client the last tick whose reports it compared, the mismatch count, the first
 * differing tick, whether the digests differ now, every client's short digest of that tick, the round trips and the
 * window. PRESENTATION ONLY: kept here for the in-session page and the overlay (gate.sync_view); nothing of the
 * simulation, the wire or the permits reads it, and a missing or malformed one changes nothing.
 *   NGSYNC|1|<token>|<slot>|<compared>|<mismatches>|<first>|<diverged>|<digests>|<rtt>|<k>|<pilot>
 * Older gates ignore it (an unknown datagram: protocols 4 and 5). Needs secret, stats.slot, GetTickCount64. */
#define SYNC_VIEW_TEXT_MAX 400u
static char sync_view_text[SYNC_VIEW_TEXT_MAX];   /* the fields after <slot>, as the relay sent them */
static uint64_t sync_view_count;                  /* NGSYNC datagrams taken */
static uint64_t sync_view_refused;                /* ours, but too long or with other characters */
static ULONGLONG sync_view_at;                    /* GetTickCount64 of the last one taken */
/* 1: the datagram was an NGSYNC of this client (taken or refused); 0: something else. */
static int sync_view_receive(const char *reply,size_t length) {
    char head[64];
    int n=snprintf(head,sizeof(head),"NGSYNC|1|%s|%u|",secret,stats.slot);
    if(!reply || n<=0 || (size_t)n>=sizeof(head) || length<=(size_t)n || memcmp(reply,head,(size_t)n)) return 0;
    size_t rest=length-(size_t)n;
    if(rest>=SYNC_VIEW_TEXT_MAX) {++sync_view_refused;return 1;}
    for(size_t i=0;i<rest;i++) {
        char c=reply[(size_t)n+i];
        if(!(c=='|' || c==',' || c==':' || c=='-' || (c>='0' && c<='9') || (c>='a' && c<='f'))) {++sync_view_refused;return 1;}
    }
    memcpy(sync_view_text,reply+n,rest);sync_view_text[rest]=0;
    ++sync_view_count;sync_view_at=GetTickCount64();
    return 1;
}
/* "age_ms=<since the last> count=<taken> view=<fields>", 0 before the first one. */
static int sync_view_status(char *out,size_t capacity) {
    if(!sync_view_count || !out || !capacity) return 0;
    ULONGLONG now=GetTickCount64();
    int n=snprintf(out,capacity,"age_ms=%llu count=%llu refused=%llu view=%s",(unsigned long long)(now-sync_view_at),
                   (unsigned long long)sync_view_count,(unsigned long long)sync_view_refused,sync_view_text);
    return n>0 && (size_t)n<capacity?n:0;
}
static void sync_view_reset(void) {sync_view_text[0]=0;sync_view_count=sync_view_refused=0;sync_view_at=0;}
