"""A player's own Timelines progress for the multiplayer game: the rewards X4 gives the main game per player.

X4 keeps Timelines progress per profile, in userdata.xml: lib_scenario writes <gamestart id>_best_rating when a scenario
ends (1 to 5 stars), and the scenario hub writes hub_a<n>s<m>_complete. Single player reads it at every start or load
(md Story_Research_Abandoned_Ships: an abandoned ship per finished scenario; Setup_DLC_Timelines: sectors and the
epilogue). A multiplayer client runs in a launcher profile, so its X4 sees nobody's progress (profile.prepare never copies
userdata.xml). Here each player's launcher, on that player's own PC, reads only the keys below from that player's OWN
profile (ownsettings.own_profile: the same folder the settings import reads), read only, and hands them to its own
client's config (native_gate_timelines_own). The probe (tools/dev/native_gate_timelines.lua) tells the session in the
game's first ticks, through the lockstep input, so every client holds the same table for every slot; our MD
(tools/dev/native_gate_timelines.py) gives each entitled player its own copy of each reward.

Read only: the file is opened for reading, at most MAX_BYTES, parsed without entity expansion, and nothing else of the
own profile is touched; the log names the keys found, never a path or a profile id. X4LS_TIMELINES=0 turns it off.
Test clients (x4ls play/join lanes) never read an own profile: X4LS_TEST_TIMELINES gives them ratings ('1=race_1:3,
escort_1:1;2=dragonfyre:2'), or X4LS_TEST_OWN_PROFILE names a test folder whose userdata.xml is read (test_line).
"""
import os
import re
from pathlib import Path
from xml.etree import ElementTree

USERDATA = 'userdata.xml'
MAX_BYTES = 4 << 20
# The keys X4's main-game rewards read (story_research_abandoned_ships.xml, setup_dlc_timelines.xml), in the wire's order:
# the probe sends the ratings as a list in this order (native_gate_timelines.lua KEYS, native_gate_timelines.py KEYS).
# Each is <scenario>_best_rating, the last the hub's epilogue step (hub_a6s4_complete).
KEYS = ('scenario_protect_object', 'scenario_dragonfyre', 'scenario_race_1', 'scenario_race_2', 'scenario_race_3',
        'scenario_escort_1', 'scenario_waveattack_antigone', 'scenario_tharkas_cascade', 'scenario_khaak_boss_battle',
        'scenario_presidents_end_1', 'scenario_m0_boss_battle', 'hub_a6s4')
RATING_MAX = 99            # a rating is 1..5 stars; a larger or odd value is clamped, never trusted as more
SCENARIO = re.compile(r'(scenario_[a-z0-9_]+)_best_rating')
HUB = re.compile(r'(hub_a6s4)_complete')
TEST_SLOT = re.compile(r'([1-8])=(.*)')
TEST_PAIR = re.compile(r'([a-z0-9_]+):(\d{1,2})')


def enabled():
    return (os.environ.get('X4LS_TIMELINES') or '1').strip().lower() not in ('0', 'false', 'no', 'off')


def short(key):
    """The config's name of a key: 'race_1' for scenario_race_1, 'hub_a6s4' for the hub step."""
    return key[len('scenario_'):] if key.startswith('scenario_') else key


def parse(data):
    """{key: rating} of a userdata.xml's bytes: only KEYS, only positive integers (clamped to RATING_MAX). A file that
    does not parse gives {}."""
    if not data or len(data) > MAX_BYTES or b'<!ENTITY' in data or b'<!DOCTYPE' in data:
        return {}
    try:
        root = ElementTree.fromstring(data)
    except ElementTree.ParseError:
        return {}
    found = {}
    for child in root:
        tag = str(child.tag).lower()
        m = SCENARIO.fullmatch(tag) or HUB.fullmatch(tag)
        if not m or m.group(1) not in KEYS:
            continue
        try:
            value = int(float((child.text or '').strip()))
        except ValueError:
            continue
        if value >= 1:
            found[m.group(1)] = max(found.get(m.group(1), 0), min(value, RATING_MAX))
    return dict(sorted(found.items()))


def read(folder):
    """The ratings of an X4 profile folder's userdata.xml, read only; {} when there is none."""
    path = Path(folder) / USERDATA
    try:
        if not path.is_file() or path.stat().st_size > MAX_BYTES:
            return {}
        with open(path, 'rb') as f:        # read only: the own profile is never opened for writing
            return parse(f.read(MAX_BYTES + 1))
    except OSError:
        return {}


def config_line(ratings):
    """The client config's line for these ratings ('' when none: the probe then tells the session an empty table)."""
    if not ratings:
        return ''
    body = ', '.join(f'{short(k)} = {int(v)}' for k, v in sorted(ratings.items()) if k in KEYS)
    return f'X4LAN_CONFIG.native_gate_timelines_own = {{ratings = {{{body}}}}}\n'


def note(ratings):
    """What the launcher log says (no path, no profile id)."""
    if not ratings:
        return 'timelines: no Timelines rewards in the own profile'
    return 'timelines: own Timelines progress ' + ', '.join(f'{short(k)}={v}' for k, v in sorted(ratings.items()))


def own_line(log=None, own=None):
    """A player path's config line: the ratings of the player's own profile (ownsettings.own_profile, or own)."""
    from . import ownsettings
    if not enabled():
        return ''
    source = Path(own) if own else ownsettings.own_profile()
    ratings = read(source) if source else {}
    if log:
        log(note(ratings))
    return config_line(ratings)


def test_ratings(text, slot):
    """X4LS_TEST_TIMELINES for slot (test only): 'K=key:rating,key:rating;K2=...' with the short names; {} for none."""
    for part in (text or '').split(';'):
        m = TEST_SLOT.fullmatch(part.strip())
        if not m or int(m.group(1)) != int(slot):
            continue
        out = {}
        for pair in m.group(2).split(','):
            p = TEST_PAIR.fullmatch(pair.strip())
            if not p:
                continue
            key = p.group(1) if p.group(1) == 'hub_a6s4' else 'scenario_' + p.group(1)
            if key in KEYS and int(p.group(2)) >= 1:
                out[key] = min(int(p.group(2)), RATING_MAX)
        return dict(sorted(out.items()))
    return {}


def test_line(slot, log=None):
    """A test client's line (x4ls play/join lanes): X4LS_TEST_TIMELINES, else the userdata.xml of the test own profile
    X4LS_TEST_OWN_PROFILE names for this slot; '' without either (lanes never read a player's own profile)."""
    if not enabled():
        return ''
    text = os.environ.get('X4LS_TEST_TIMELINES')
    if text:
        ratings = test_ratings(text, slot)
    else:
        from . import profile
        folder = profile.test_own_profile(os.environ.get('X4LS_TEST_OWN_PROFILE'), slot)
        ratings = read(folder) if folder else {}
        if not folder:
            return ''
    if log:
        log(f'client {slot}: ' + note(ratings) + ' (test)')
    return config_line(ratings)
