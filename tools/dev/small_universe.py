"""Test universes with fewer sectors (test only, never in a release kit): X4's own galaxy with most clusters taken out.

    python tools/dev/small_universe.py [--game C:/x4-900-pinned] [--check]

Writes tests/fixtures/universes/x4mp_universe_<size>/ for each size below: a content.xml and a diff of X4's galaxy macro
(maps/xu_ep2_universe/galaxy.xml) that removes every cluster of the main galaxy not in the size's list, and every jump
gate or accelerator link with an end in a removed cluster. Our own XML: it names X4's cluster and gate connections, and
copies nothing of the game's files. --check compares the files on disk with what the installed game gives (exit 1 when
they differ). x4ls --universe tiny|small (src/lockstep/launcher/universe.py) runs a test session in one of them.

Why a diff of X4's galaxy and not a galaxy macro of our own: 404 of the stations of god.xml and 1093 of the jobs of
jobs.xml place themselves by <location class="galaxy" macro="xu_ep2_universe_macro"> (read from 9.00, 3 Dec 2026). A galaxy
under another name would start without them: no faction ships, no traders, almost no stations. With the same galaxy
macro every stock start is unchanged (the existing tests switch with one setting), the stations and jobs of the kept
sectors come as in the full game, and the galaxy's own quotas are met inside the kept clusters (most also have cluster
and sector caps, so the world shrinks with the map).

What a small universe cannot stand in for (the release check keeps a full-galaxy pass): the economy at its full scale
(trade, war, faction expansion across the map), anything a story or plot needs outside the kept clusters (their
scripts log a missing sector and stop or skip), long flights across the map, the map menu's full extent and its cost,
memory and step time of the whole universe, and the saves of earlier sessions (a full-galaxy save loads only in the full
galaxy: a small universe is chosen when a session is captured, and every save of that session carries it).
"""
import argparse
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'src'))

GALAXY_FILE = 'maps/xu_ep2_universe/galaxy.xml'
GALAXY_MACRO = 'XU_EP2_universe_macro'
OUT = ROOT / 'tests/fixtures/universes'
DLCS = ('ego_dlc_boron', 'ego_dlc_mini_01', 'ego_dlc_mini_02', 'ego_dlc_pirate', 'ego_dlc_split', 'ego_dlc_terran',
        'ego_dlc_timelines')

# The clusters each size keeps (X4 cluster numbers), with what needs them. tiny: the core test scenarios; small: tiny
# and the clusters the mission and story tests and the other test starts reach.
TINY = {
    14: 'Argon Prime: custom_creative (snapshot 005, the action tests\' two-player snapshot), the identity tool\'s stock sector',
    23: 'Sacred Relic: x4ep1_gamestart_discover',
    100: 'Sol, Asteroid Belt: the cadet story; its jump gate to Getsu Fune (release check explore, gates/accelerators)',
    101: 'Sol, Mars: x4ep1_gamestart_terran1 (the cadet start of the release check, action tests, mission matrix)',
    102: 'Sol, Venus: the release check story flight (STORY_SECTOR), the cadet story',
    104: 'Sol, Earth and The Moon: the cadet story and the Terran story',
    48: 'Getsu Fune: the far side of the Asteroid Belt\'s jump gate',
    503: 'Windfall IV Aurora\'s Dream: x4ep1_gamestart_pirate1, the release check death test (Xenon stages)',
    502: 'Windfall III The Hoard: the gate between Windfall IV and Avarice',
    500: 'Avarice I, IV, V: the release check death test (the Tide)',
}
SMALL = {**TINY, **{
    1: 'Grand Exchange: x4ep1_gamestart_scientist, the players tool\'s example sector',
    4: 'Nopileos\' Fortune: a sector of the identity tool\'s stock save',
    6: 'Black Hole Sun: beside Windfall IV',
    7: 'The Reach: beside Argon Prime',
    13: 'Second Contact: beside Argon Prime',
    22: 'Pious Mists: beside Sacred Relic',
    29: 'Hatikvah\'s Choice: beside Argon Prime',
    31: 'Heretic\'s End: perf_stats\' quiet sector',
    47: 'Trinity Sanctum: x4ep1_gamestart_fight',
    106: 'Sol, Mercury: beside Venus',
    107: 'Sol, Jupiter: beside the Asteroid Belt, the Yaki story',
    108: 'Sol, Saturn: the Yaki story',
    109: 'Sol, Uranus: the Yaki story',
    110: 'Sol, Neptune: the Yaki story',
    112: 'Savage Spur: beside Getsu Fune, the Yaki story, a sector of the identity tool\'s stock save',
    408: 'Thuruk\'s Demise: a sector of the identity tool\'s stock save',
    421: 'Fires of Defeat: x4ep1_gamestart_split2',
    709: 'Cardinal\'s Domain: beside Sacred Relic',
}}
SIZES = {'tiny': TINY, 'small': SMALL}
CLUSTER = re.compile(r'Cluster_(\d+)_connection', re.I)


def galaxy_sources(game):
    """[(source, XML bytes)] of X4's galaxy file: the base game's, then each official DLC's diff of it (read only)."""
    from lockstep.launcher import gamedata
    game = Path(game)
    found = []
    for source, folder, pattern in [('base', game, '[0-9][0-9].cat')] + [(d, game / 'extensions' / d, 'ext_[0-9][0-9].cat') for d in DLCS]:
        for cat in sorted(folder.glob(pattern)) if folder.is_dir() else []:
            offset = 0
            with open(cat.with_suffix('.dat'), 'rb') as dat:
                for path, size in gamedata.index(cat):
                    if path.lower() == GALAXY_FILE:
                        dat.seek(offset)
                        found.append((source, dat.read(size)))
                    offset += size
    if not found or found[0][0] != 'base':
        raise SystemExit(f'{game}: no {GALAXY_FILE} in the base game')
    return found


def galaxy_parts(sources):
    """(clusters {number: connection name}, links {connection name: (cluster, cluster)}) of the galaxy macro with every DLC's
    additions: the cluster connections (ref clusters) and the jump gate and accelerator links (ref destination)."""
    clusters, links = {}, {}

    def take(connection):
        name, ref = connection.get('name'), connection.get('ref')
        if ref == 'clusters':
            m = CLUSTER.fullmatch(name or '')
            if not m:
                raise SystemExit(f'cluster connection {name!r} without a cluster number')
            clusters[int(m.group(1))] = name
        elif ref == 'destination':
            inner = connection.find('macro')
            ends = [CLUSTER.search(connection.get('path') or ''), CLUSTER.search(inner.get('path') or '' if inner is not None else '')]
            if not all(ends):
                raise SystemExit(f'link {name!r}: no cluster at one of its ends')
            links[name] = (int(ends[0].group(1)), int(ends[1].group(1)))

    for source, data in sources:
        root = ET.fromstring(data)
        if root.tag == 'macros':
            macro = next((m for m in root.iter('macro') if (m.get('name') or '').lower() == GALAXY_MACRO.lower()), None)
            if macro is None:
                raise SystemExit(f'{source}: no galaxy macro {GALAXY_MACRO}')
            for connection in macro.iter('connection'):
                take(connection)
        elif root.tag == 'diff':
            for op in root:
                if op.tag == 'add' and GALAXY_MACRO.lower() in (op.get('sel') or '').lower():
                    for connection in op.iter('connection'):
                        take(connection)
                elif op.tag in ('remove', 'replace'):
                    raise SystemExit(f'{source}: a {op.tag} in the galaxy diff ({op.get("sel")}): not expected')
    return clusters, links


def content_xml(size, keep):
    return ('<?xml version="1.0" encoding="utf-8"?>\n'
            f'<content id="x4mp_universe_{size}" name="X4 Online test universe: {size}" '
            f'description="Test only (X4 Online developers): X4\'s galaxy with {len(keep)} clusters, for test sessions that need less memory. '
            'Never for a game of people." author="X4 Online" version="100" date="2026-12-03" save="1" enabled="0">\n'
            + ''.join(f'  <dependency id="{d}" optional="true" />\n' for d in DLCS)
            + '</content>\n')


def galaxy_diff(size, keep, clusters, links):
    sel = f"/macros/macro[@name='{GALAXY_MACRO}']/connections/connection[@name='%s']"
    lines = ['<?xml version="1.0" encoding="utf-8"?>',
             f'<!-- X4 Online test universe "{size}" (tools/dev/small_universe.py; test only): X4\'s own galaxy with these',
             f'     {len(keep)} clusters, every other cluster and every link with an end outside them removed.']
    lines += [f'     {n:>3}  {SIZES[size][n]}' for n in sorted(keep)]
    lines += ['-->', '<diff>']
    removed = [n for n in sorted(clusters) if n not in keep]
    lines += [f'  <remove sel="{sel % clusters[n]}" silent="true" />' for n in removed]
    cut = [name for name, (a, b) in sorted(links.items()) if a not in keep or b not in keep]
    lines += [f'  <remove sel="{sel % name}" silent="true" />' for name in cut]
    lines += ['</diff>', '']
    return '\n'.join(lines), removed, cut


def build(game):
    clusters, links = galaxy_parts(galaxy_sources(game))
    out = {}
    for size, keep in SIZES.items():
        missing = sorted(set(keep) - set(clusters))
        if missing:
            raise SystemExit(f'{size}: clusters {missing} are not in this game\'s galaxy')
        text, removed, cut = galaxy_diff(size, set(keep), clusters, links)
        kept_links = [name for name, (a, b) in links.items() if a in keep and b in keep]
        out[size] = {'content.xml': content_xml(size, keep), GALAXY_FILE: text,
                     'summary': f'{size}: {len(keep)} of {len(clusters)} clusters kept, {len(removed)} removed; '
                                f'{len(kept_links)} of {len(links)} links kept, {len(cut)} removed'}
    return out


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--game', type=Path, default=Path('C:/x4-900-pinned'), help='an X4 9.00 installation (read only)')
    p.add_argument('--check', action='store_true', help='compare the files on disk with what the game gives')
    a = p.parse_args(argv)
    differ = []
    for size, files in build(a.game).items():
        print(files.pop('summary'))
        folder = OUT / f'x4mp_universe_{size}'
        for rel, text in files.items():
            path = folder / rel
            if a.check:
                if not path.is_file() or path.read_text(encoding='utf-8') != text:
                    differ.append(str(path))
            else:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text, encoding='utf-8', newline='\n')
    for path in differ:
        print(f'differs from the game: {path}')
    return 1 if differ else 0


if __name__ == '__main__':
    sys.exit(main())
