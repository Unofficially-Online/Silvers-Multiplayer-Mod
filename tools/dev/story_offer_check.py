"""Did the Terran story offer its first mission after the Terran cadet mission? Read from a save of a session.

Stock X4 (ego_dlc_terran md/story_yaki.xml, game 9.00): the cadet mission's clean-up (GS_Terran1
Ch2_Clean_Up_Terran_Cadet_Gamestart_Mission) signals Story_Yaki's Activate_Story, which signals Offer_Management. That one
makes the offer's actor and starts two ways to the offer (Create_Mission_Offer: the plot offer "Terran war intro 1" in the
map's MISSION OFFERS tab, then the wingmate's lines and the help text "A new story mission is now available"):

- Mission_Offer_Terran_Cadet_Shortcut (onfail cancel, checked once when Offer_Management completes): the player is in the
  Terran outpost's sector or a Terran sector, has the Terran dock relation and holds the sector's access licence of the
  Terrans (Mars needs outercore_access); then 10 minutes later, the same check again, the offer;
- Create_Mission_Offer itself: the player's entity enters such a sector (same relation and licence rule), or a Terran
  relation change while in one.

A slot k >= 2 plays its own copy Story_Yaki_P<k> (native_gate_plot_copies.py); in factions mode the copy reads the slot's
faction x4lan_player<k> where the stock script reads the player faction, so that faction needs its start's Terran
licences (native_gate_player_identity.xml, step 'reputation'; rk24's stall: none, the shortcut was cancelled at once).

Verdict per slot: offered (Create_Mission_Offer ran), pending (the 10-minute shortcut runs), stalled (Offer_Management ran,
the shortcut was cancelled and no offer came: the player has to change sector into a Terran sector it may enter), not
activated (the cadet mission is not finished, or the debug activation was not given). Exit 1 when a slot asked for with
--want is not in that state.

  py -3.12 tools/dev/story_offer_check.py RUN/saves/c1-t19800.xml.gz --want 2=offered --want 3=offered
"""
import argparse
import gzip
import re
import sys

CUES = ('Activate_Story', 'Offer_Management', 'Mission_Offer_Terran_Cadet_Shortcut', 'Create_Mission_Offer',
        'Mission_Offer_Wingmate_Hint', 'Ch1_Escort')
SCRIPT = re.compile(r'<script id="\d+" name="(Story_Yaki(?:_P(\d))?)"')
CUE = re.compile(r'<cue (.*?)(/?)>')
ATTR = re.compile(r'(\w+)="([^"]*)"')
FACTION = re.compile(r'<faction id="([^"]+)"')
LICENCE = re.compile(r'<licence type="([^"]+)" factions="([^"]*)"')
VERDICTS = ('offered', 'pending', 'stalled', 'not_activated')


def read(lines):
    """{slot: {'cues': {name: state}, 'licences': [terran licence types]}} from a save's lines (slot 1: the stock script and
    the player faction; slot k: Story_Yaki_P<k> and x4lan_player<k>)."""
    out = {}
    script = faction = None
    depth = 0
    for line in lines:
        s = line.strip()
        if script is None and faction is None:
            m = SCRIPT.match(s)
            if m:
                script, depth = int(m.group(2) or 1), 0
                out.setdefault(script, {'cues': {}, 'licences': []})
                continue
            m = FACTION.match(s)
            if m and not s.endswith('/>'):
                fid = m.group(1)
                k = 1 if fid == 'player' else int(fid[len('x4lan_player'):]) if re.fullmatch(r'x4lan_player\d', fid) else None
                if k is not None:
                    faction = k
                    out.setdefault(k, {'cues': {}, 'licences': []})
            continue
        if script is not None:
            if s.startswith('</script>'):
                script = None
                continue
            m = CUE.match(s)
            if m:
                a = dict(ATTR.findall(m.group(1)))
                if a.get('name') in CUES:
                    out[script]['cues'].setdefault(a['name'], a.get('state', 'waiting'))
            continue
        if s.startswith('</faction>'):
            faction = None
            continue
        m = LICENCE.match(s)
        if m and 'terran' in m.group(2).split():
            out[faction]['licences'].append(m.group(1))
    return {k: v for k, v in out.items() if v['cues']}


def verdict(cues):
    if cues.get('Create_Mission_Offer') in ('active', 'complete') or cues.get('Ch1_Escort') in ('active', 'complete'):
        return 'offered'
    if cues.get('Offer_Management') not in ('active', 'complete'):
        return 'not_activated'
    if cues.get('Mission_Offer_Terran_Cadet_Shortcut') == 'active':
        return 'pending'
    return 'stalled'


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    p.add_argument('save', help='a save of the session (.xml.gz: periodic, milestone or a person\'s)')
    p.add_argument('--want', action='append', default=[], metavar='K=VERDICT', help=f'slot K must be one of {VERDICTS}')
    args = p.parse_args(argv)
    want = {}
    for item in args.want:
        k, _, v = item.partition('=')
        if not k.isdigit() or v not in VERDICTS:
            p.error(f'--want {item!r}: K=one of {VERDICTS}')
        want[int(k)] = v
    with gzip.open(args.save, 'rt', encoding='utf-8', errors='replace') as f:
        slots = read(f)
    code = 0
    for k in sorted(set(slots) | set(want)):
        row = slots.get(k)
        if row is None:
            print(f'slot {k}: no Terran story script in the save')
            code = 1
            continue
        v = verdict(row['cues'])
        cues = ' '.join(f'{name}={row["cues"].get(name, "-")}' for name in CUES)
        ok = k not in want or want[k] == v
        code |= 0 if ok else 1
        print(f'slot {k}: {v}{"" if ok else " (want " + want[k] + ")"} terran_licences={",".join(row["licences"]) or "-"} {cues}')
    return code


if __name__ == '__main__':
    sys.exit(main())
