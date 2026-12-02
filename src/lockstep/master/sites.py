"""Relay sites (1 Dec 2026): the master can name several places a relay may run (a region and its IPv4 address, each
with a UDP echo on the master's echo port), the players measure their round trip to each echo before they are ready,
and a relay-mode game runs at the site whose slowest player is nearest: the game's pace is its worst link.

Today the master starts relays on its own machine only: a chosen site elsewhere is logged and the best site of this
machine is used (a relay agent on the other servers is the next step; renting them is the owner's decision). With no
--relay-site the master is one site, 'local'."""
import re

REGION = re.compile(r'[a-z0-9][a-z0-9-]{0,23}')
SITES_MAX = 8
PING_MAX_MS = 5000


def parse_site(text):
    """REGION=IPv4 (the --relay-site option) -> (region, host)."""
    region, equals, host = str(text).partition('=')
    region, host = region.strip().lower(), host.strip()
    parts = host.split('.')
    if not equals or not REGION.fullmatch(region) or len(parts) != 4 or not all(p.isdigit() and int(p) < 256 for p in parts):
        raise ValueError(f'a relay site is REGION=IPv4 (region a-z, 0-9, -), not {text!r}')
    return region, host


def parse_pings(value):
    """A player's measured round trips {region: ms} (from its ready or its new game), checked; ValueError names why."""
    if value is None:
        return {}
    if not isinstance(value, dict) or len(value) > SITES_MAX:
        raise ValueError(f'pings: at most {SITES_MAX} regions with their round trip in ms')
    out = {}
    for region, ms in value.items():
        if not isinstance(region, str) or not REGION.fullmatch(region) or isinstance(ms, bool) \
                or not isinstance(ms, (int, float)) or not 0 <= ms <= PING_MAX_MS:
            raise ValueError(f'pings: region names and 0..{PING_MAX_MS} ms')
        out[region] = float(ms)
    return out


def choose(regions, pings):
    """The region (of `regions`, in order) whose slowest measured player is nearest; players without measurements do
    not count, a region a measuring player could not reach counts as unreachable for it. None when nobody measured."""
    measured = [p for p in pings if p]
    if not regions or not measured:
        return None
    def worst(region):
        return max(p.get(region, float('inf')) for p in measured)
    best = min(regions, key=lambda region: (worst(region), regions.index(region)))
    return best if worst(best) != float('inf') else None
