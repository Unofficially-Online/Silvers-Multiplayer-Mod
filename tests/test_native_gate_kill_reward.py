"""A kill's reward and its notices for the player who earned it (3 Dec live report on 0.25.1: a player 2's kill of a criminal
ship made no sound or notice on player 2's client).

Static checks: each player's own relay script (tools/dev/native_gate_defaults.py slot_relay_md, shipped with the overlay's MD
patches, named slot k's by the probe before the first tick), the gate's capacity for the names, and the
md/notifications.xml patch (tools/dev/native_gate_quiet_notifications.xml). With lxml and the read-only stock
md/notifications.xml (X4LAN_GAMEDATA's or the x4-re copy): every selector of the diff hits one node, the reward booking
keeps its earner, the trigger hands the stock use case (the same table) to the earner's relay and keeps the stock signal
as the fallback. The C half (notice frames inside a slot's scope, player 1's place trees) is the gate's own test
(build_native_gate.py --test). Nothing here runs X4.
"""
import copy
import os
from pathlib import Path
import re
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
DEV = ROOT / 'tools/dev'
ENGINE = ROOT / 'src/native/engine'
sys.path.insert(0, str(DEV))
import native_gate_defaults as defaults  # noqa: E402
from native_text import module  # noqa: E402

try:
    from lxml import etree
except ImportError:
    etree = None
RE = Path(os.environ.get('X4_RE', ROOT.parent / 'x4-re'))
GAMEDATA = os.environ.get('X4LAN_GAMEDATA')
STOCK = [p for p in ([Path(GAMEDATA) / 'base/md/notifications.xml'] if GAMEDATA else []) +
         [RE / 'gamescripts/resolved/base/md/notifications.xml'] if p.is_file()]
SKIP_STOCK = 'needs the stock md/notifications.xml read only: X4LAN_GAMEDATA/base/md or the x4-re copy (and lxml)'
PATCH = DEV / 'native_gate_quiet_notifications.xml'
TRIGGER = ("/mdscript/cues/cue[@name='Init']/cues/cue[@name='IllegalActivity']/cues/cue[@name='ReputationTriggerStart']"
           "/cues/cue[@name='ReputationTrigger']")
ACCUMULATE = "/mdscript/cues/cue[@name='Init']/cues/cue[@name='IllegalActivity']/cues/cue[@name='AccumulateRewards']"


def patched():
    """The stock script with our diff applied as X4 applies it: an attribute replaced or added (type="@name"), elements
    added before, after, prepended or appended."""
    doc = etree.parse(str(STOCK[0]))
    for op in etree.parse(str(PATCH)).getroot():
        if not isinstance(op.tag, str):
            continue
        nodes = doc.xpath(op.get('sel'))
        assert len(nodes) == 1, (op.get('sel'), len(nodes))
        node = nodes[0]
        if op.tag == 'replace':
            if hasattr(node, 'attrname'):
                node.getparent().set(node.attrname, op.text)
            else:
                kids = [copy.deepcopy(k) for k in op if isinstance(k.tag, str)]
                assert len(kids) == 1
                node.getparent().replace(node, kids[0])
            continue
        if op.get('type', '').startswith('@'):
            node.set(op.get('type')[1:], op.text)
            continue
        kids = [copy.deepcopy(k) for k in op if isinstance(k.tag, str)]
        pos = op.get('pos')
        if pos == 'after':
            for k in reversed(kids):
                node.addnext(k)
        elif pos == 'before':
            for k in kids:
                node.addprevious(k)
        elif pos == 'prepend':
            for k in reversed(kids):
                node.insert(0, k)
        else:
            for k in kids:
                node.append(k)
    return doc


class RelayScriptTests(unittest.TestCase):
    def test_one_relay_per_slot_named_by_the_script(self):
        self.assertEqual(defaults.SLOT_RELAYS, tuple(range(1, 9)))
        for k in defaults.SLOT_RELAYS:
            md = ET.fromstring(defaults.slot_relay_md(k).encode('utf-8'))
            self.assertEqual(md.get('name'), f'X4LAN_SlotP{k}')
            cue = md.find("cues/cue[@name='Relay']")
            self.assertEqual(cue.get('instantiate'), 'true')
            self.assertIsNotNone(cue.find('conditions/event_cue_signalled'))
            guard = cue.find('actions/do_if')
            # only its own player, and only as that player (a frame refused its scope sees player 1)
            self.assertIn(f'@global.$X4LAN_Players.{{{k}}} == player.entity', guard.get('value'))
            self.assertIn('event.param.{1} == player.entity', guard.get('value'))
            kinds = [c.tag for c in guard]
            self.assertEqual(kinds, ['debug_text', 'set_value', 'signal_cue_instantly'])
            self.assertEqual(guard.find('set_value').get('name'), 'event.param.{4}.$done')   # set before the signal
            self.assertEqual(guard.find('signal_cue_instantly').get('cue'), 'event.param.{2}')
            self.assertEqual(guard.find('signal_cue_instantly').get('param'), 'event.param.{3}')

    def test_shipped_with_the_patches_on_every_platform(self):
        with tempfile.TemporaryDirectory() as tmp:
            defaults.ship_files(Path(tmp), [])
            self.assertEqual(sorted(p.name for p in (Path(tmp) / 'md').glob('x4lan_slot_p*.xml')),
                             sorted(f'x4lan_slot_p{k}.xml' for k in range(1, 9)))
        with tempfile.TemporaryDirectory() as tmp:
            defaults.ship_md(Path(tmp))
            self.assertEqual(len(list((Path(tmp) / 'md').glob('x4lan_slot_p*.xml'))), 8)
            self.assertTrue((Path(tmp) / 'md/notifications.xml').is_file())

    def test_the_probe_names_each_relay_for_its_slot_before_the_first_tick(self):
        probe = (DEV / 'native_gate_probe.lua').read_text(encoding='utf-8')
        at = probe.index("gate.mpp_first('X4LAN_SlotP'..k,k)")
        block = probe[probe.rindex('if cfg.native_gate_missions_per_player==true and gate.mpp_first then', 0, at):at]
        self.assertIn('for k=1,8 do', block)
        self.assertLess(at, probe.index("if gate.mpp_sched then log('MPP_SCHED"))   # with the other names, before the arm ends

    def test_the_gate_holds_every_name(self):
        text = module(ENGINE / 'players/missions/mission_owners.h')
        first = int(re.search(r'#define MPP_FIRST (\d+)u', text).group(1))
        plot_copies, cover, relays = 2 * 8, len(defaults.COVER_SLOTS), len(defaults.SLOT_RELAYS)
        self.assertGreaterEqual(first, plot_copies + cover + relays)


@unittest.skipUnless(STOCK and etree is not None, SKIP_STOCK)
class NotificationsPatchTests(unittest.TestCase):
    def test_every_selector_hits_one_node(self):
        patched()   # asserts inside

    def test_the_booking_keeps_its_earner(self):
        doc = patched()
        first = doc.xpath(ACCUMULATE + "/actions/do_if[@value='$faction and $object']")[0][0]
        self.assertEqual(first.tag, 'do_if')
        self.assertEqual(first.get('value'), 'global.$X4LAN_Players?')
        self.assertEqual(first[0].get('name'), '$npc.$X4LAN_RewardPlayer')
        self.assertEqual(first[0].get('exact'), 'player.entity')

    def test_the_trigger_hands_the_stock_use_case_to_the_earner(self):
        stock = etree.parse(str(STOCK[0]))
        stock_signal = stock.xpath(TRIGGER + "/actions/do_if/do_if/signal_cue_instantly[@cue='md.NPC_UseCases.UseCase']")[0]
        doc = patched()
        signal = doc.xpath(TRIGGER + "/actions/do_if/do_if/signal_cue_instantly[@cue='md.NPC_UseCases.UseCase']")[0]
        self.assertEqual(signal.get('chance'), 'if $X4LAN_Relay.$done then 0 else 100')   # the fallback: stock, as before
        self.assertEqual(signal.get('param'), stock_signal.get('param'))
        relay = signal.getprevious()
        answer = relay.getprevious()
        self.assertEqual((answer.tag, answer.get('name'), answer.get('exact')), ('set_value', '$X4LAN_Relay', 'table[$done = false]'))
        self.assertEqual(relay.tag, 'do_if')
        use = relay.find('set_value')
        self.assertEqual(use.get('name'), '$X4LAN_Use')
        # [earner, the stock cue, the stock table, the answer]
        norm = lambda s: re.sub(r'\s+', ' ', s).strip()
        self.assertTrue(use.get('exact').startswith('[$curdata.{1}.$X4LAN_RewardPlayer, md.NPC_UseCases.UseCase, '))
        self.assertIn(norm(stock_signal.get('param')), norm(use.get('exact')))
        self.assertTrue(use.get('exact').endswith(', $X4LAN_Relay]'))
        self.assertEqual(relay.find('include_actions').get('ref'), 'X4LAN_SlotRelay')
        # the cleanup signal after it is the stock one
        self.assertEqual(signal.getnext().get('cue'), 'Cleanup_ReputationTrigger')

    def test_the_library_signals_only_the_earners_relay(self):
        doc = patched()
        lib = doc.xpath("/mdscript/cues/library[@name='X4LAN_SlotRelay']")
        self.assertEqual(len(lib), 1)
        branches = [c for c in lib[0].find('actions') if c.tag in ('do_if', 'do_elseif')]
        self.assertEqual([b.get('value') for b in branches], [f'$X4LAN_K == {k}' for k in range(1, 9)])
        self.assertEqual([b.find('signal_cue_instantly').get('cue') for b in branches], [f'md.X4LAN_SlotP{k}.Relay' for k in range(1, 9)])
        self.assertTrue(all(b.find('signal_cue_instantly').get('param') == '$X4LAN_Use' for b in branches))


if __name__ == '__main__':
    unittest.main()
