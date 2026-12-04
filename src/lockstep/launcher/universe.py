"""Test universes with fewer sectors (test only): x4ls --universe tiny|small, or X4LS_UNIVERSE=tiny|small.

A test universe is X4's own galaxy with most clusters taken out (tests/fixtures/universes/x4mp_universe_<size>, made by
tools/dev/small_universe.py: which clusters each keeps and what it cannot stand in for). It is an extension each test
client's view links and profile enables (game.extra_sources), so its X4 needs less memory and less work per step.

The universe is the save's: a session is captured in one (x4ls snapshot / new-session --universe small) and every save
of it names the universe's extension in its <patches> header (content.xml save="1"). x4ls play, session, resume and
continue read that header and run the session's universe without being told (follow_save); a contradicting
--universe or X4LS_UNIVERSE is refused, as is a save of a universe this checkout does not have.

Never in a release kit: the folders live under tests/, which a kit leaves out (tools/make_release_kit.py REPO_LEFT_OUT),
so in a kit only the full galaxy exists and --universe is refused.
"""
import os
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
ENV = 'X4LS_UNIVERSE'
SIZES = ('tiny', 'small')
FULL = 'full'
FOLDERS = ROOT / 'tests' / 'fixtures' / 'universes'
PREFIX = 'x4mp_universe_'
_PATCH = re.compile(r'<patch\b[^>]*\bextension="' + PREFIX + r'([a-z]+)"')


def current():
    """The universe asked for (X4LS_UNIVERSE): 'tiny', 'small' or None for the full galaxy."""
    name = (os.environ.get(ENV) or '').strip().lower()
    if name in ('', FULL):
        return None
    if name not in SIZES:
        raise SystemExit(f'{ENV}={name!r}: a test universe is one of {", ".join(SIZES)} (or {FULL})')
    return name


def folder(name):
    path = FOLDERS / f'{PREFIX}{name}'
    if not (path / 'content.xml').is_file():
        raise SystemExit(f'test universe {name!r}: {path} is missing (test universes are in a checkout\'s tests/fixtures, '
                         'never in a release kit; tools/dev/small_universe.py makes them)')
    return path


def folders():
    """[the extension folder of the universe asked for] or [] (the full galaxy)."""
    name = current()
    return [str(folder(name))] if name else []


def choose(name):
    """x4ls --universe NAME: the universe of this command and of the X4 and tools it starts."""
    if name is None:
        return
    os.environ[ENV] = name.lower()
    current()
    if name.lower() != FULL:
        folder(name.lower())


def of_save(save):
    """The test universe a save was made in ('tiny', 'small') or None (the full galaxy, or not a readable save)."""
    from .game import save_head
    head = save_head(save)
    if not head:
        return None
    start = head.find('<patches')
    end = head.find('<history', start) if start >= 0 else -1
    found = _PATCH.search(head[start:end if end > start else len(head)]) if start >= 0 else None
    return found.group(1) if found else None


def follow_save(save, log=print):
    """Before a session starts from `save`: its universe becomes this run's. A --universe or X4LS_UNIVERSE that names
    another one is refused (a save of one galaxy never loads in another)."""
    if not save:
        return current()
    made_in, asked = of_save(save), current()
    if asked and asked != made_in:
        raise SystemExit(f'{save}: a save of the {made_in or FULL} galaxy; {ENV} / --universe asks for {asked}')
    if (os.environ.get(ENV) or '').strip().lower() == FULL and made_in:
        raise SystemExit(f'{save}: a save of the test universe {made_in}; {ENV} / --universe asks for {FULL}')
    if made_in:
        if made_in not in SIZES:
            raise SystemExit(f'{save}: a save of the test universe {made_in!r}, which this checkout does not have')
        choose(made_in)
        log(f'test universe {made_in} (the save\'s): {folder(made_in)}')
    return made_in


_REMOVED = re.compile(r"connection\[@name='Cluster_(\d+)_connection'\]", re.I)
_SECTOR_CLUSTER = re.compile(r'cluster_(\d+)_', re.I)


def removed_clusters(name):
    """The cluster numbers a test universe takes out of X4's galaxy (read from its galaxy diff)."""
    text = (folder(name) / 'maps' / 'xu_ep2_universe' / 'galaxy.xml').read_text(encoding='utf-8')
    return {int(n) for n in _REMOVED.findall(text)}


def refusal(place, name=None):
    """Why a start or a hull at `place` (a sector or zone macro) cannot be in the test universe (None: it can, or the full
    galaxy)."""
    name = name or current()
    found = _SECTOR_CLUSTER.search(place or '')
    if not name or not found:
        return None
    if int(found.group(1)) in removed_clusters(name):
        return f'{place} is outside the test universe {name} (tools/dev/small_universe.py lists the clusters it keeps)'
    return None
