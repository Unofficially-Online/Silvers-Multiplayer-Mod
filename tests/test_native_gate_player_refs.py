"""The player references of a continued session (tools/dev/native_gate_player_refs.py): the check of a save, the repoint's
plan, its edits in the continue's copy (src/lockstep/launcher/milestone.py one_player) and the generated MD. A synthetic save
in X4's line shape (own text); the MD is checked for its form, not run: what X4 does with it is measured live (r2)."""
import gzip
import io
import json
import os
from contextlib import redirect_stdout
from pathlib import Path
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
sys.path.insert(0, str(ROOT / 'src'))
import native_gate_milestones as milestones  # noqa: E402
import native_gate_player_refs as refs  # noqa: E402
from lockstep.launcher import milestone  # noqa: E402

try:
    from lxml import etree
except ImportError:
    etree = None
RE = Path(os.environ.get('X4_RE', ROOT.parent / 'x4-re'))
MD_XSD = RE / 'gamescripts/resolved/base/libraries/md.xsd'

# Slots 1, 2, 3 and 8: player objects 0x100.. in ships 0x110..; X4's own (slot 1's) is named.
SLOTS = {str(k): {'player': f'{k * 0x100:016x}', 'ship': f'{k * 0x100 + 0x10:016x}'} for k in (1, 2, 3, 8)}
P = {k: k * 0x100 for k in (1, 2, 3, 8)}
SHIP = {k: k * 0x100 + 0x10 for k in (1, 2, 3, 8)}
SCRIPTS = {'GS_Terran1_P2': 2, 'Story_Yaki_P3': 3}   # the session's story copies (script_owners)


def ship(k):
    named = ' name="{1021,402}"' if k == 1 else ''
    return [f'<component class="ship_s" macro="ship_ter_s_fighter_01_a_macro" owner="player" id="[0x{SHIP[k]:x}]">', '<connections>',
            '<connection connection="player">',
            f'<component class="player" macro="character_player_terran_macro" connection="room"{named} owner="player" id="[0x{P[k]:x}]">',
            '</component>', '</connection>', '</connections>', '</component>']


def save_text(owners=True, md_vars=True):
    lines = ['<?xml version="1.0" encoding="UTF-8"?>', '<savegame>', '<info>', '<game start="x4ep1_gamestart_terran1"/>', '</info>',
             '<universe>', '<component class="galaxy" macro="xu_ep2_universe_macro" id="[0x1]">', '<connections>',
             '<connection connection="ships">']
    for k in (1, 2, 3, 8):
        lines += ship(k)
    lines += ['</connection>', '</connections>', '</component>', '</universe>',
              '<refs type="string">', '<ref id="5" string="$x"/>', '</refs>',
              '<refs type="list">',
              '<ref id="10">', '<value type="cue" value="50"/>', '<value type="component" value="[0x999]"/>', '<value type="cue" value="60"/>',
              '<value type="cue" value="71"/>', '<value type="cue" value="51"/>', '</ref>',
              '<ref id="11">', '<value type="integer" value="3"/>', '<value type="integer" value="2"/>', '<value type="integer" value="8"/>',
              '<value type="integer" value="3"/>', '<value type="integer" value="1"/>', '</ref>',
              f'<ref id="12">', '<value type="integer"/>', f'<value type="component" value="[0x{P[2]:x}]"/>', '<value type="list" value="12"/>', '</ref>',
              '<ref id="13">', f'<value type="component" value="[0x{P[1]:x}]"/>', f'<value type="component" value="[0x{P[2]:x}]"/>', '</ref>',
              '<ref id="14"/>', '</refs>',
              '<refs type="group">', '<ref id="20">', '<members>', f'<member id="[0x{SHIP[3]:x}]"/>', '</members>', '</ref>', '</refs>',
              '<vars>', '<value name="$X4LAN_Players" type="list" value="13"/>', '</vars>',
              '<md>',
              '<script id="1" name="GenericMissions">', '<cue id="40" name="Manager" state="complete">', '<cue id="41" name="SelectMission" state="waiting">',
              '<instances>',
              '<cue id="50" state="complete">', '<vars>', f'<value name="$X4LAN_Owner" type="component" value="[0x{P[3]:x}]"/>', '</vars>', '</cue>',
              '<cue id="60" state="complete">', '<vars>', f'<value name="$X4LAN_Owner" type="component" value="[0x{P[8]:x}]"/>', '</vars>', '</cue>',
              '<cue id="51" state="complete">', '<vars>', f'<value name="$X4LAN_Owner" type="component" value="[0x{P[2]:x}]"/>', '</vars>', '</cue>',
              '</instances>', '</cue>', '</cue>', '</script>',
              '<script id="2" name="GM_Destroy_Objects">', '<cue id="70" name="GenerateGenericMission" state="waiting">', '<instances>',
              '<cue id="71" state="complete">', '<cue id="72" state="waiting">', '<vars>',
              f'<value name="$X4LAN_Owner" type="component" value="[0x{P[3]:x}]"/>', '</vars>', '</cue>', '</cue>',
              '</instances>', '</cue>', '</script>',
              '<script id="3" name="GS_Terran1_P2">', '<cue id="80" name="Start" state="complete">', '<vars>',
              f'<value name="$CurrentPlayerShip" type="component" value="[0x{SHIP[1]:x}]"/>',
              f'<value name="$Mine" type="component" value="[0x{SHIP[2]:x}]"/>',
              '<value name="$Things" type="list" value="12"/>', '<value name="$Wing" type="group" value="20"/>', '</vars>',
              '<cue id="81" name="Ch2_2_Approach_TraderWreck_Ref" state="complete">', '<vars>',
              f'<value name="$ApproachObject" type="component" value="[0x{P[1]:x}]"/>', '</vars>', '</cue>', '</cue>', '</script>',
              '<script id="4" name="Story_Terran_Prelude">', '<cue id="90" name="Prelude_Approach" state="complete">', '<vars>',
              f'<value name="$ApproachObject" type="component" value="[0x{P[3]:x}]"/>', '</vars>', '</cue>', '</script>',
              '<script id="5" name="Story_Yaki_P3">', '<cue id="91" name="Start" state="complete">', '<vars>',
              f'<value name="$Player" type="component" value="[0x{P[3]:x}]"/>', '</vars>', '</cue>', '</script>',
              '<script id="6" name="Upkeep">', '<cue id="95" name="Acquire" state="waiting">', '<vars>',
              f'<value name="$Object" type="component" value="[0x{SHIP[2]:x}]"/>', f'<value name="$Boss" type="component" value="[0x{P[1]:x}]"/>',
              '</vars>', '</cue>', '</script>',
              '<script id="7" name="X4LAN_PilotRespawn">', '<cue id="99" name="State" state="complete">', '<vars>',
              f'<value name="$P" type="component" value="[0x{P[2]:x}]"/>', '</vars>', '</cue>', '</script>']
    if md_vars:
        lines += ['<vars>'] + (['<value name="$X4LAN_Owners" type="list" value="10"/>', '<value name="$X4LAN_OwnerSlots" type="list" value="11"/>']
                               if owners else []) + ['<value name="$Other" type="list" value="14"/>', '</vars>']
    lines += ['</md>', '<missions>', '<mission id="72" type="destroy">', f'<objective step="1" target="[0x{P[3]:x}]"/>', '</mission>', '</missions>',
              '<aidirector>', '<entity id="[0x3f0]">',
              '<script id="9" name="orders.base" label="loop">', '<vars>', f'<value name="$object" type="component" value="[0x{SHIP[3]:x}]"/>', '</vars>', '</script>',
              '<script id="10" name="order.fight.protect.ship" attention="visible" label="start">', '<command type="protect">',
              f'<param type="component" value="[0x{SHIP[3]:x}]"/>', '</command>', '<vars>',
              f'<value name="$target" type="component" value="[0x{SHIP[3]:x}]"/>', f'<value name="$leaderpilot" type="component" value="[0x{P[3]:x}]"/>',
              f'<value name="$X4LAN_Escorted" type="component" value="[0x{P[3]:x}]"/>', '</vars>', '</script>',
              '<script id="11" name="order.patrol" label="start">', '<vars>', f'<value name="$boss" type="component" value="[0x{P[8]:x}]"/>', '</vars>',
              '</script>', '</entity>', '</aidirector>', '</savegame>']
    return '\n'.join(lines) + '\n'


def write(path, text):
    with gzip.open(path, 'wb') as f:
        f.write(text.encode())
    return path


class RefsTests(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.root = Path(self.dir.name)

    def judged(self, text=None, live=False):
        save = write(self.root / 's.xml.gz', text or save_text())
        objects = refs.objects_of(SLOTS)
        s = refs.scan(save, objects)
        removed = set() if live else {o for o in s.players if o != P[1]}
        findings, counts = refs.judge(s, objects, removed, SCRIPTS, P[1])
        return save, s, findings, counts

    def test_the_owners_of_the_saves_missions_and_offers(self):
        # in the mission manager's order: the owner table (cue 72 under the claimed 71; its 999 is a cue that had ended, as
        # X4 saves it), a slot's own script, a stock script that is player 1's here, and nobody's
        text = save_text().replace('<missions>\n', '<missions>\n<offer id="50" name="x"/>\n<mission id="81" active="1"/>\n<mission id="90"/>\n<mission id="95"/>\n')
        _, s, _, _ = self.judged(text)
        self.assertEqual((s.accepted, s.offers), (['81', '90', '95', '72'], ['50']))
        self.assertEqual(refs.mission_owners(s, SCRIPTS, ('Story_Terran_Prelude', 'GS_Terran1_P2')), [2, 1, 0, 3])
        self.assertEqual(refs.owner(s, '50', refs.owner_table(s), SCRIPTS), (3, 'table'))

    def test_the_check_names_every_reference_that_is_not_its_holders_own(self):
        _, s, findings, counts = self.judged()
        self.assertEqual(sorted(s.players), [P[1], P[2], P[3], P[8]])
        got = {(f.where, f.cue, f.var): (f.why, f.fix, f.owner, f.held, f.kind, f.target) for f in findings}
        self.assertEqual(got, {
            # the owner table: slot 3's and slot 8's offers, held their own removed objects: the slot's new one (MD)
            ('md', '50', '$X4LAN_Owner'): ('removed', 'md', 3, 3, 'player', 3),
            ('md', '60', '$X4LAN_Owner'): ('removed', 'md', 8, 8, 'player', 8),
            # a cue slot 1 owns holding slot 2's removed object: slot 1's own, written in the copy
            ('md', '51', '$X4LAN_Owner'): ('removed', 'save', 1, 2, 'player', 1),
            # a mission's cue under an owned ancestor (the owner table's nearest)
            ('md', '72', '$X4LAN_Owner'): ('removed', 'md', 3, 3, 'player', 3),
            # slot 2's story copy (by its script): player 1's ship and object
            ('md', '80', '$CurrentPlayerShip'): ('other', 'save', 2, 1, 'ship', 2),
            ('md', '81', '$ApproachObject'): ('other', 'md', 2, 1, 'player', 2),
            # ...and slot 2's removed object inside a list (its own list too: walked once)
            ('md', '80', '$Things{2}'): ('removed', 'unsupported', 2, 2, 'player', 2),
            # ...and slot 3's ship in a group
            ('md', '80', '$Wing{group}'): ('other', 'unsupported', 2, 3, 'ship', 2),
            # a shared script's step that slot 3 took: slot 3's new object
            ('md', '90', '$ApproachObject'): ('removed', 'md', None, 3, 'player', 3),
            ('md', '91', '$Player'): ('removed', 'md', 3, 3, 'player', 3),
            # a cue nobody owns holding slot 2's ship: named, right as it is
            ('md', '95', '$Object'): ('unowned_other', 'none', None, 2, 'ship', None),
            # the wingmate's protect order: started over by a signal to the ship it protects; another AI script named
            ('ai', 0x3f0, '$leaderpilot'): ('removed', 'signal', None, 3, 'player', SHIP[3]),
            ('ai', 0x3f0, '$X4LAN_Escorted'): ('removed', 'signal', None, 3, 'player', SHIP[3]),
            ('ai', 0x3f0, '$boss'): ('removed', 'none', None, 8, 'player', None),
            # a mission's objective target
            ('mission', '72', 'target'): ('removed', 'none', None, 3, 'player', None)})
        self.assertEqual(counts['ours'], 1)                         # X4LAN_PilotRespawn keeps its own
        self.assertEqual(counts['own'], 2)                          # slot 2's own ship; player 1's object in a shared cue
        rows = [refs.row(f) for f in findings]
        self.assertIn('PLAYER_REF why=other fix=save where=md owner=2/script holds=1:ship obj=0x110 cue=80 path=GS_Terran1_P2.Start '
                      'var=$CurrentPlayerShip target=2', rows)
        self.assertIn('PLAYER_REF why=removed fix=signal where=ai owner=-/- holds=3:player obj=0x300 cue=0x3f0 path=order.fight.protect.ship '
                      'var=$leaderpilot target=0x310', rows)

    def test_a_running_sessions_save_names_only_another_players_objects(self):
        _, _, findings, _ = self.judged(live=True)
        self.assertEqual(sorted((f.cue, f.var, f.why) for f in findings),
                         [('51', '$X4LAN_Owner', 'other'), ('80', '$CurrentPlayerShip', 'other'), ('80', '$Wing{group}', 'other'),
                          ('81', '$ApproachObject', 'other'), ('95', '$Object', 'unowned_other')])

    def test_the_plan_and_the_continues_copy(self):
        save, s, findings, _ = self.judged()
        p = refs.plan(s, findings, refs.objects_of(SLOTS), P[1])
        self.assertEqual(p.vars, ['$X4LAN_Owner', '$CurrentPlayerShip', '$ApproachObject', '$Player'])
        self.assertEqual(p.slots, [2, 3, 8])
        self.assertEqual(p.ships, [SHIP[3]])
        self.assertEqual(p.entries, [('50', 3, 1, 0), ('60', 8, 1, 0), ('51', 1, 1, P[1]), ('72', 3, 1, 0), ('80', 2, 2, SHIP[2]),
                                     ('81', 2, 3, 0), ('90', 3, 3, 0), ('91', 3, 4, 0)])
        self.assertEqual(refs.block(p)['slots'], [2, 3, 8])
        out = self.root / 'copy.xml.gz'
        kept, removed = milestone.one_player(save, out, f'{P[1]:016x}', None, None, p.edits)
        self.assertEqual((kept, sorted(removed)), (f'{P[1]:016x}', [f'{P[k]:016x}' for k in (2, 3, 8)]))
        with gzip.open(out, 'rt') as f:
            text = f.read()
        doc = ET.fromstring(text)                                   # still one whole document
        self.assertEqual(text.count('<component class="player"'), 1)
        self.assertIn(f'<value name="$CurrentPlayerShip" type="component" value="[0x{SHIP[2]:x}]"/>', text)   # written anew
        self.assertIn(f'<value name="$Mine" type="component" value="[0x{SHIP[2]:x}]"/>', text)
        self.assertEqual(text.count(f'value="[0x{P[1]:x}]"/>\n</vars>\n</cue>\n<cue id="60"'), 0)
        cue51 = text[text.index('<cue id="51"'):]
        self.assertTrue(cue51.startswith(f'<cue id="51" state="complete">\n<vars>\n<value name="$X4LAN_Owner" type="component" value="[0x{P[1]:x}]"/>'))
        pools = {r.get('id'): r for r in doc.find("refs[@type='list']")}
        md_vars = {v.get('name'): v.get('value') for v in doc.find('md').find('vars')}
        self.assertEqual(list(md_vars)[:5], list(refs.LISTS))      # right after the md-level <vars>, before the save's own
        self.assertEqual(md_vars['$X4LAN_Owners'], '10')
        cues, slots, names, want, ships = (pools[md_vars[name]] for name in refs.LISTS)
        self.assertEqual(md_vars['$X4LAN_RefCues'], '21')          # past the highest pool ID of every pool
        self.assertEqual([(v.get('type'), v.get('value')) for v in cues], [('cue', c) for c in ('50', '60', '51', '72', '80', '81', '90', '91')])
        self.assertEqual([v.get('value') for v in slots], ['3', '8', '1', '3', '2', '2', '3', '3'])
        self.assertEqual([v.get('value') for v in names], ['1', '1', '1', '1', '2', '3', '3', '4'])
        self.assertEqual([(v.get('type'), v.get('value')) for v in want],
                         [('integer', None), ('integer', None), ('component', '[0x100]'), ('integer', None), ('component', '[0x210]'),
                          ('integer', None), ('integer', None), ('integer', None)])
        self.assertEqual([v.get('value') for v in ships], ['[0x310]'])
        # the copy judged again as the continued session loads it: only what the MD repoints, gone (read as null)
        side = {k: v for k, v in SLOTS.items() if k == '1'}
        s2 = refs.scan(out, refs.objects_of(SLOTS))
        again, _ = refs.judge(s2, refs.objects_of(SLOTS), {P[2], P[3], P[8]}, SCRIPTS, P[1])
        self.assertNotIn(('80', '$CurrentPlayerShip'), [(f.cue, f.var) for f in again])
        self.assertNotIn(('51', '$X4LAN_Owner'), [(f.cue, f.var) for f in again])
        self.assertTrue(side)

    def test_a_save_without_md_level_variables_gets_them(self):
        save, s, findings, _ = self.judged(save_text(owners=False, md_vars=False))
        p = refs.plan(s, findings, refs.objects_of(SLOTS), P[1])
        out = self.root / 'copy.xml.gz'
        milestone.one_player(save, out, f'{P[1]:016x}', None, None, p.edits)
        with gzip.open(out, 'rt') as f:
            doc = ET.fromstring(f.read())
        self.assertEqual([v.get('name') for v in doc.find('md').find('vars')], list(refs.LISTS))
        # without the owner table the generic offers are nobody's: each its holder's own
        self.assertIn(('50', 3, 1, 0), p.entries)

    def test_nothing_to_repoint_edits_nothing(self):
        text = save_text()
        for k in (2, 3, 8):
            text = text.replace(f'[0x{P[k]:x}]"/>\n</vars>', f'[0x{P[1]:x}]"/>\n</vars>')
        save, s, findings, _ = self.judged(text)
        p = refs.plan(s, [f for f in findings if f.fix in ('none', 'unsupported')], refs.objects_of(SLOTS), P[1])
        self.assertEqual((p.edits, p.entries, p.ships), ({}, [], []))

    def test_a_save_that_holds_the_lists_already_is_refused(self):
        text = save_text().replace('<value name="$Other" type="list" value="14"/>', '<value name="$X4LAN_RefCues" type="list" value="14"/>')
        _, s, findings, _ = self.judged(text)
        with self.assertRaisesRegex(refs.RefsError, 'already'):
            refs.plan(s, findings, refs.objects_of(SLOTS), P[1])

    def test_an_edit_that_is_not_written_stops_the_copy(self):
        save, s, findings, _ = self.judged()
        p = refs.plan(s, findings, refs.objects_of(SLOTS), P[1])
        edits = dict(p.edits)
        edits[10 ** 6] = ('after', b'x')
        with self.assertRaisesRegex(milestone.ContinueError, 'not written'):
            milestone.one_player(save, self.root / 'copy.xml.gz', f'{P[1]:016x}', None, None, edits)

    def test_the_md_repoints_and_checks_every_entry(self):
        save, s, findings, _ = self.judged()
        p = refs.plan(s, findings, refs.objects_of(SLOTS), P[1])
        block = refs.block(p)
        text = refs.refs_md(block)
        root = ET.fromstring(text.split('\n', 2)[2])
        cue = root.find('cues/cue')
        self.assertEqual((cue.get('name'), cue.get('instantiate'), cue.get('checkinterval')), ('Repoint', 'true', '1s'))
        self.assertEqual(cue.find('conditions/check_value').get('value'),
                         'md.$X4LAN_RefCues? and global.$X4LAN_Players? and @global.$X4LAN_Players.{2}.exists and '
                         '@global.$X4LAN_Players.{3}.exists and @global.$X4LAN_Players.{8}.exists')
        actions = cue.find('actions')
        self.assertEqual([r.get('name') for r in actions.findall('remove_value')], [f'md.{n}' for n in refs.LISTS])   # once per set
        sets = [e.get('name') for e in actions.iter('set_value')]
        for name in p.vars:
            self.assertIn(f'$c.{name}', sets)
        rows = [e.get('text') for e in actions.iter('debug_text')]
        self.assertTrue(rows[0].startswith("'[X4LAN] PLAYER_REF n=%s slot=%s cue=%s var=%s was=%s now=%s result=%s"))
        self.assertTrue(rows[1].startswith("'[X4LAN] PLAYER_REFS checked=%s repointed=%s right=%s wrong=%s gone=%s changed=%s ships=%s/%s "
                                           "vars=$X4LAN_Owner,$CurrentPlayerShip,$ApproachObject,$Player"))
        self.assertEqual([e.get('param') for e in actions.iter('signal_objects')], [f"'{refs.SIGNAL}'"])
        if etree is not None and MD_XSD.is_file() and os.environ.get('X4LAN_MD_XSD'):
            schema = etree.XMLSchema(etree.parse(str(MD_XSD)))
            schema.assertValid(etree.fromstring(text.split('\n', 2)[2].encode()))

    @unittest.skipUnless(etree is not None and MD_XSD.is_file() and os.environ.get('X4LAN_MD_XSD'),
                         'the stock md.xsd takes about two minutes to compile: X4LAN_MD_XSD=1')
    def test_the_md_is_valid_md(self):
        save, s, findings, _ = self.judged()
        text = refs.refs_md(refs.block(refs.plan(s, findings, refs.objects_of(SLOTS), P[1])))
        etree.XMLSchema(etree.parse(str(MD_XSD))).assertValid(etree.fromstring(text.split('\n', 2)[2].encode()))

    def test_the_session_block_is_checked_and_the_md_written_from_it(self):
        save, s, findings, _ = self.judged()
        block = refs.block(refs.plan(s, findings, refs.objects_of(SLOTS), P[1]))
        cont = {'format': milestones.CONTINUE_FORMAT, 'name': 'c1-t3600', 'slots': {}, 'refs': block}
        self.assertIs(milestones.check_continue(cont), cont)
        for bad in ({'vars': ['$a"/><x']}, {'vars': ['$X', '$X']}, {'slots': [1]}, {'slots': [9]}, {'entries': -1}, {'format': 'x'}):
            with self.assertRaises(milestones.MilestoneError):
                milestones.check_continue(dict(cont, refs=dict(block, **bad)))
        out = self.root / 'overlay'
        self.assertEqual(refs.write_md(out, {'continue': cont}), [refs.MD_FILE])
        self.assertIn('$c.$CurrentPlayerShip', (out / refs.MD_FILE).read_text(encoding='utf-8'))
        self.assertEqual(refs.write_md(self.root / 'none', {'continue': dict(cont, refs=dict(block, entries=0, ships=0))}), [])
        self.assertEqual(refs.write_md(self.root / 'none', {'continue': {'name': 'x'}}), [])
        self.assertEqual(refs.write_md(self.root / 'none', {}), [])

    def test_the_cli_prints_one_row_per_finding_and_the_count(self):
        save = write(self.root / 'c1-t3600.xml.gz', save_text())
        (self.root / 'c1-t3600.json').write_text(json.dumps({'slots': SLOTS, 'session': {'slots': {
            '2': {'plots': [{'copy': 'GS_Terran1_P2'}]}, '3': {'plots': [{'copy': 'Story_Yaki_P3'}]}}}}))
        out = io.StringIO()
        with redirect_stdout(out):
            code = refs.main(['check', str(save)])
        lines = out.getvalue().splitlines()
        self.assertEqual(code, 1)
        self.assertEqual(len([l for l in lines if l.startswith('PLAYER_REF ')]), 15)
        self.assertEqual(lines[-1], 'PLAYER_REFS findings=15 wrong=14 other=3 removed=11 unowned_other=1 own=2 ours=1')
        out = io.StringIO()
        with redirect_stdout(out):
            refs.main(['check', str(save), '--live'])
        self.assertEqual(out.getvalue().splitlines()[-1], 'PLAYER_REFS findings=5 wrong=4 other=4 unowned_other=1 own=8 ours=1')


if __name__ == '__main__':
    unittest.main()
