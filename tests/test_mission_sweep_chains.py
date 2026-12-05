"""The chains half of the mission sweep (tools/dev/mission_chains.py with tools/dev/mission_chain_ends.py, mission_sweep.py
chains and report, op chain_take in tools/dev/native_gate_ui_replay_core.lua, mission_matrix.add_overlay_file).

Mocked: the scripts are made-up MD files, the rows made-up log lines, the Lua op runs under LuaJIT with mocked offers.
StockScriptTests read the stock game's unpacked data (X4LAN_GAMEDATA, default .local/x4ls/gamedata; skipped without it):
the names the watch uses exist in the stock scripts, and the real entries' ends are judged from made-up rows. None of it
is evidence of the game's behaviour: a chains session's own rows are. With X4LAN_MD_XSD=1 the watch MD is validated
against the stock md.xsd (X4LAN_X4RE, about two minutes to compile).
"""
import importlib.util
import json
import os
import sys
from pathlib import Path
import re
import tempfile
import unittest
from unittest import mock
import xml.etree.ElementTree as ET

from lupa.luajit21 import LuaRuntime

ROOT = Path(__file__).resolve().parents[1]
DEV = ROOT / 'tools/dev'
sys.path.insert(0, str(ROOT / 'src'))
from lockstep.launcher.gamedata import current as gamedata_tree  # noqa: E402  (the cache's tree)
GAMEDATA = gamedata_tree(Path(os.environ.get('X4LAN_GAMEDATA', ROOT / '.local/x4ls/gamedata')))
X4RE = Path(os.environ.get('X4LAN_X4RE', ROOT.parent / 'x4-re'))


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, ROOT / path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


chains = load('mission_chains_t', 'tools/dev/mission_chains.py')
sweep = load('mission_sweep_chains_t', 'tools/dev/mission_sweep.py')
matrix = load('mission_matrix_chains_t', 'tools/dev/mission_matrix.py')

OFFER_PLOT = '''<mdscript name="Story_Test">
 <cues>
  <cue name="Start">
   <conditions><event_cue_signalled cue="md.Setup.Start"/></conditions>
   <cues>
    <cue name="Debug_Talk">
     <conditions><event_conversation_next_section actor="$Someone" section="debug_story"/></conditions>
    </cue>
    <cue name="Ch1_Intro">
     <conditions><event_cue_signalled/></conditions>
     <cues>
      <cue name="Ch1_Create_Offer">
       <conditions><event_cue_signalled/></conditions>
       <actions><create_offer cue="$Mission" actor="$Leader" type="missiontype.plot" faction="faction.argon"/></actions>
       <cues>
        <cue name="Ch1_Accepted">
         <conditions><event_object_signalled object="$Leader" param="'accept'"/></conditions>
        </cue>
       </cues>
      </cue>
     </cues>
    </cue>
    <cue name="Ch2_Next"><conditions><event_cue_signalled/></conditions></cue>
    <cue name="Ch3_Force"><conditions><event_cue_signalled/></conditions></cue>
    <cue name="Repeat" instantiate="true"><conditions><event_cue_signalled/></conditions></cue>
   </cues>
  </cue>
 </cues>
</mdscript>'''

TALK_PLOT = '''<mdscript name="Story_Talk">
 <cues>
  <cue name="Start">
   <conditions><event_cue_signalled cue="md.Setup.Start"/></conditions>
   <cues>
    <cue name="Menu_Started"><conditions><event_conversation_started actor="$Dal"/></conditions></cue>
    <cue name="Menu_Option"><conditions><event_conversation_next_section actor="$Dal" section="talk_story_menu"/></conditions></cue>
    <cue name="Ch1_Begin"><conditions><event_cue_signalled/></conditions></cue>
   </cues>
  </cue>
 </cues>
</mdscript>'''

GUILD = '''<mdscript name="X4Ep1_Trade_Subscriptions">
 <cues>
  <cue name="Start">
   <cues>
    <cue name="ARG_GUILD">
     <cues>
      <cue name="ARG_GUILD_Introduction"><conditions><event_cue_signalled/></conditions></cue>
      <cue name="ARG_GUILD_Help_Out">
       <cues><cue name="ARG_GUILD_Help_Out_Register"/></cues>
      </cue>
     </cues>
    </cue>
   </cues>
  </cue>
 </cues>
</mdscript>'''

# A guild script that keeps its own threads, as x4ep1_trade_subscriptions.xml does, and a DLC's that names it as
# $ManagerCue, as x4ep1_war_split.xml names md.X4Ep1_War_Subscriptions.Start.
THREAD_GUILD = '''<mdscript name="X4Ep1_Guild_Test">
 <cues>
  <cue name="Start" namespace="this">
   <conditions><event_cue_signalled cue="md.Setup.Start"/></conditions>
   <cues>
    <cue name="TEST_GUILD" namespace="this">
     <cues>
      <cue name="TEST_GUILD_Introduction"><conditions><event_cue_signalled/></conditions></cue>
      <cue name="TEST_GUILD_Haul">
       <cues>
        <cue name="TEST_GUILD_Haul_Register"><actions><set_value name="$ThreadID" exact="'$TEST_GUILD_haul'"/></actions></cue>
       </cues>
      </cue>
      <cue name="TEST_GUILD_Gather">
       <cues>
        <cue name="TEST_GUILD_Preemptive_Gather"><actions><set_value name="$ThreadID" exact="'$TEST_GUILD_gather'"/></actions></cue>
       </cues>
      </cue>
     </cues>
    </cue>
    <cue name="Register_Thread" instantiate="true"><conditions><event_cue_signalled/></conditions></cue>
    <cue name="Thread_Accepted" instantiate="true"><conditions><event_cue_signalled/></conditions></cue>
    <cue name="Cleanup_Thread" instantiate="true"><conditions><event_cue_signalled/></conditions></cue>
   </cues>
  </cue>
 </cues>
</mdscript>'''

DLC_GUILD = '''<mdscript name="X4Ep1_War_Test">
 <cues>
  <cue name="Start">
   <cues>
    <cue name="WAR_GUILD" namespace="this">
     <actions><set_value name="$ManagerCue" exact="md.X4Ep1_Guild_Test.Start"/></actions>
     <cues>
      <cue name="WAR_GUILD_Raid">
       <cues>
        <cue name="WAR_GUILD_Raid_Register"><actions><set_value name="$ThreadID" exact="'$war_guild_raid'"/></actions></cue>
       </cues>
      </cue>
     </cues>
    </cue>
   </cues>
  </cue>
 </cues>
</mdscript>'''

# The stock tutorials' pattern: the offer in Trigger, its accept heard inside an instantiated conversation cue, the cue
# Tutorial makes the mission, the last step removes it as 'tutorialcompleted' and every end signals Cleanup.
TUTORIAL = '''<mdscript name="Tutorial_test">
 <cues>
  <cue name="Start" namespace="this">
   <conditions><event_cue_signalled cue="md.Setup.Start"/></conditions>
   <cues>
    <cue name="Trigger" checkinterval="5s">
     <conditions><check_value value="player.computer"/></conditions>
     <actions><create_offer cue="Start" actor="player.computer" type="missiontype.tutorial" faction="faction.player"/></actions>
     <cues>
      <cue name="Offer">
       <cues>
        <cue name="ConversationStarted" instantiate="true">
         <conditions><event_conversation_started actor="player.computer"/></conditions>
         <cues>
          <cue name="AcceptMission"><conditions><event_object_signalled object="player.computer" param="'accept'"/></conditions></cue>
         </cues>
        </cue>
       </cues>
      </cue>
      <cue name="Tutorial">
       <conditions><event_cue_signalled/></conditions>
       <actions><create_mission cue="Start" offercue="Start"/></actions>
       <cues>
        <cue name="Tutorial_Init"><actions><set_value name="$SignalList" exact="[]"/><set_value name="$Index" exact="0"/></actions></cue>
        <cue name="Tutorial_TriggerNext" instantiate="true">
         <conditions><event_cue_signalled/></conditions>
         <actions>
          <set_value name="$Index" operation="add"/>
          <do_if value="$Index gt $SignalList.count">
           <remove_mission cue="Start" type="tutorialcompleted"/>
           <signal_cue cue="Cleanup"/>
          </do_if>
         </actions>
        </cue>
        <cue name="Cleanup"><conditions><event_cue_signalled/></conditions><actions><reset_cue cue="Trigger"/></actions></cue>
       </cues>
      </cue>
     </cues>
    </cue>
   </cues>
  </cue>
 </cues>
</mdscript>'''

# A crisis-like script: its chapters live in a library that another script's cue runs.
LIBRARY_PLOT = '''<mdscript name="Crisis_Test">
 <cues>
  <cue name="StaticData" namespace="this"/>
  <library name="Start" namespace="this">
   <cues>
    <cue name="Ch1_Threat"><conditions><event_cue_signalled/></conditions></cue>
    <cue name="TriggerCrisis"><conditions><event_cue_signalled/></conditions></cue>
   </cues>
  </library>
 </cues>
</mdscript>'''

# The HQ plot's shape (x4ep1_mentor_subscription.xml): a side cue before Start, the phases under Start (each signalled
# by the one before it), a research mission of its own cue whose mission cue is instantiated and whose end cue cancels
# its own parent.
HQ_PLOT = '''<mdscript name="Mentor_Test">
 <cues>
  <cue name="Side_Cue"><conditions><event_cue_signalled cue="md.Setup.Start"/></conditions></cue>
  <cue name="Start" namespace="this">
   <conditions><event_cue_signalled cue="md.Setup.Start"/></conditions>
   <cues>
    <cue name="Phase_First">
     <conditions><event_cue_signalled/></conditions>
     <cues><cue name="Phase_First_Step"><conditions><event_cue_signalled/></conditions></cue></cues>
    </cue>
    <cue name="Phase_Second"><conditions><event_cue_signalled/></conditions></cue>
    <cue name="RM_Test" namespace="this">
     <conditions><event_cue_completed cue="Phase_Second"/></conditions>
     <cues>
      <cue name="RM_Test_Mission">
       <cues>
        <cue name="RM_Test_StartMission" instantiate="true">
         <conditions><event_cue_signalled/></conditions>
         <actions><create_mission cue="namespace" name="'test'"/></actions>
        </cue>
        <cue name="RM_Test_Delivered">
         <conditions><event_cue_signalled/></conditions>
         <actions><remove_mission cue="namespace" type="completed"/><cancel_cue cue="RM_Test_Mission"/></actions>
        </cue>
       </cues>
      </cue>
     </cues>
    </cue>
   </cues>
  </cue>
 </cues>
</mdscript>'''

# A DLC's diff adding a world under Start, as ego_dlc_boron/md/terraforming.xml does
DIFF = '''<diff>
 <add sel="//cue[@name='Start']/cues">
  <cue name="Ch4_Added"><conditions><event_cue_signalled/></conditions></cue>
 </add>
 <add sel="//cue[@name='Ch2_Next']/actions"><set_value name="$X" exact="1"/></add>
</diff>'''


def game(root):
    md = Path(root) / 'base/md'
    md.mkdir(parents=True)
    (md / 'story_test.xml').write_text(OFFER_PLOT)
    (md / 'story_talk.xml').write_text(TALK_PLOT)
    (md / 'x4ep1_trade_subscriptions.xml').write_text(GUILD)
    (md / 'x4ep1_guild_test.xml').write_text(THREAD_GUILD)
    (md / 'x4ep1_war_test.xml').write_text(DLC_GUILD)
    (md / 'tutorial_test.xml').write_text(TUTORIAL)
    (md / 'crisis_test.xml').write_text(LIBRARY_PLOT)
    (md / 'mentor_test.xml').write_text(HQ_PLOT)
    dlc = Path(root) / 'ego_dlc_test/md'
    dlc.mkdir(parents=True)
    (dlc / 'story_test.xml').write_text(DIFF)
    return Path(root)


ENTRIES = [{'id': 'plot:story_test', 'family': 'plot', 'script': 'story_test', 'files': ['base/md/story_test.xml'], 'scope': 'universal'},
           {'id': 'plot:story_talk', 'family': 'plot', 'script': 'story_talk', 'files': ['base/md/story_talk.xml'], 'scope': 'individual'},
           {'id': 'guild:x4ep1_trade_subscriptions:ARG_GUILD_Help_Out', 'family': 'guild', 'script': 'x4ep1_trade_subscriptions',
            'files': ['base/md/x4ep1_trade_subscriptions.xml'], 'scope': 'individual'}]
MORE = [{'id': 'guild:x4ep1_guild_test:TEST_GUILD_Haul', 'family': 'guild', 'script': 'x4ep1_guild_test',
         'files': ['base/md/x4ep1_guild_test.xml'], 'scope': 'individual'},
        {'id': 'guild:x4ep1_guild_test:TEST_GUILD_Gather', 'family': 'guild', 'script': 'x4ep1_guild_test',
         'files': ['base/md/x4ep1_guild_test.xml'], 'scope': 'individual'},
        {'id': 'guild:x4ep1_war_test:WAR_GUILD_Raid', 'family': 'guild', 'script': 'x4ep1_war_test',
         'files': ['base/md/x4ep1_war_test.xml'], 'scope': 'individual'},
        {'id': 'tutorial:tutorial_test', 'family': 'tutorial', 'script': 'tutorial_test', 'files': ['base/md/tutorial_test.xml'],
         'scope': 'individual'},
        {'id': 'plot:crisis_test', 'family': 'plot', 'script': 'crisis_test', 'files': ['base/md/crisis_test.xml'], 'scope': 'universal'},
        {'id': 'plot:story_patched', 'family': 'plot', 'script': 'story_test', 'scope': 'universal',
         'files': ['base/md/story_test.xml', 'ego_dlc_test/md/story_test.xml']},
        {'id': 'generic:gm', 'family': 'generic', 'script': 'gm', 'files': [], 'scope': 'individual'}]

# Ends read "in the scripts" of the made-up entries, as tools/dev/mission_chain_ends.py holds the stock ones'.
MADE_UP_ENDS = {
    'plot:crisis_test': {'root': 'FactionLogic.Copy', 'own_watch': True,
                         'values': {'Crisis.Restart': '@md.FactionLogic.Copy.$RestartOfferTime', 'Crisis.Invasions': '@md.FactionLogic.Copy.$Invasions.count'},
                         'begin': [['value:Crisis.Invasions >=1']], 'end': [['value:Crisis.Restart set']],
                         'fail': [['FactionLogic.Copy cancelled']], 'how': 'the copy sets $RestartOfferTime'},
    'plot:story_test': {'watch': ['Ch3_Hidden_Step'], 'progress': ['Other_Script.Milestone complete'],
                        'end': [['Ch2_Next cancelled', 'value:Test.Done set']], 'fail': [['Start cancelled']],
                        'values': {'Test.Done': '@md.Story_Test.Start.$Done'},
                        'listen': [{'kind': 'event', 'key': 'Test.Boarding', 'event': 'boarded', 'detail': '@event.param2',
                                    'condition': '<event_object_signalled object="player.entity" param="\'boarded_object\'"/>'}],
                        'how': 'Ch2_Next cancelled by its own last cue, with $Done set'},
}

# The HQ-shaped plot (its root from the catalogue) and its research mission, which brings its own chain fields as
# mission_catalog.hq_mission makes them (the static parent of its instantiated mission cue in its watch list).
HQ_ENTRY = {'id': 'plot:mentor_test', 'family': 'plot', 'script': 'mentor_test', 'files': ['base/md/mentor_test.xml'],
            'scope': 'faction', 'root': 'Start'}
RESEARCH_ENTRY = {'id': 'plot:mentor_test:RM_Test', 'family': 'plot', 'script': 'mentor_test',
                  'files': ['base/md/mentor_test.xml'], 'scope': 'faction', 'root': 'RM_Test', 'test': 'watch',
                  'begins': 'once Phase_Second is done', 'take': 'start the research',
                  'watch': ['RM_Test', 'RM_Test_Mission', 'RM_Test_Delivered'], 'md_script': 'Mentor_Test',
                  'offer': None, 'accept': None, 'kind': None, 'end_cue': 'RM_Test_Delivered'}
RESEARCH_ENDS = {
    'plot:mentor_test:RM_Test': {'values': {'RM_Test.Mission': '@md.Mentor_Test.RM_Test.hasmission',
                                            'RM_Test.Precursor': '@ware.research_test_pre.research.unlocked'},
                                 'begin': [['value:RM_Test.Mission set']], 'progress': ['Other_Script.Step complete'],
                                 'end': [['value:RM_Test.Precursor set']], 'how': 'the delivery gives the precursor'},
}


def annotated(entries=None, verified=None):
    with tempfile.TemporaryDirectory() as folder:
        root = game(folder)
        entries = [dict(entry) for entry in (entries or ENTRIES)]
        with mock.patch.dict(chains.mission_chain_ends.VERIFIED, verified or {}, clear=True):
            chains.annotate(entries, root)
    return {entry['id']: entry for entry in entries}


class AnalyseTests(unittest.TestCase):
    def test_an_offer_plot_is_begun_by_its_offer_and_debug_cues_are_never_used(self):
        e = annotated()['plot:story_test']
        self.assertEqual(e['test'], 'chain')
        self.assertEqual((e['offer'], e['accept'], e['kind'], e['md_script']), ('Ch1_Create_Offer', 'Ch1_Accepted', 'plot', 'Story_Test'))
        self.assertIn('$Leader', e['take'])
        self.assertTrue(e['begins'].startswith('at the start of every game'))
        self.assertEqual(e['watch'][:3], ['Start', 'Ch1_Create_Offer', 'Ch1_Accepted'])
        self.assertIn('Ch1_Intro', e['watch'])
        self.assertIn('Ch2_Next', e['watch'])
        for name in ('Debug_Talk', 'Ch3_Force', 'Repeat'):       # a debug cue, a force cue, an instantiated cue
            self.assertNotIn(name, e['watch'])
        self.assertEqual(e['end_cue'], 'Ch2_Next')
        self.assertEqual(e['how_it_ends'], chains.UNVERIFIED)    # no verified end: the old guess, said so

    def test_a_talk_plot_is_watched_and_names_the_menu_option(self):
        e = annotated()['plot:story_talk']
        self.assertEqual(e['test'], 'watch')
        self.assertIn('talk_story_menu', e['take'])             # the story's own menu section, not the talk's start
        self.assertIn('$Dal', e['take'])

    def test_a_guild_mission_watches_its_guild_and_its_register(self):
        e = annotated()['guild:x4ep1_trade_subscriptions:ARG_GUILD_Help_Out']
        self.assertEqual(e['test'], 'watch')
        self.assertEqual(e['watch'], ['ARG_GUILD', 'ARG_GUILD_Introduction', 'ARG_GUILD_Help_Out_Register', 'ARG_GUILD_Help_Out'])
        self.assertIn('ARG_GUILD_Introduction', e['begins'])
        self.assertEqual(e['end_marks'], [])                    # no $ThreadID, no manager: no end, and it says so
        self.assertIn('no thread id', e['how_it_ends'])

    def test_a_guild_thread_ends_with_its_own_thread_on_its_managers_listeners(self):
        by_id = annotated(MORE)
        entry = by_id['guild:x4ep1_guild_test:TEST_GUILD_Haul']
        self.assertEqual(entry['thread'], '$TEST_GUILD_haul')
        self.assertEqual(entry['listen'], [{'kind': 'threads', 'manager': 'X4Ep1_Guild_Test'}])
        self.assertEqual(entry['end_marks'], [['thread:$TEST_GUILD_haul completed']])
        self.assertEqual(entry['take_marks'], [['thread:$TEST_GUILD_haul accepted']])
        self.assertEqual(entry['values']['TEST_GUILD.Subscription'], '@md.X4Ep1_Guild_Test.TEST_GUILD.$SubscriptionStatus')
        dlc = by_id['guild:x4ep1_war_test:WAR_GUILD_Raid']                  # its manager is the script it names
        self.assertEqual(dlc['listen'], [{'kind': 'threads', 'manager': 'X4Ep1_Guild_Test'}])
        self.assertEqual(dlc['end_marks'], [['thread:$war_guild_raid completed']])
        gather = by_id['guild:x4ep1_guild_test:TEST_GUILD_Gather']          # registered by a cue not named _Register
        self.assertEqual(gather['thread'], '$TEST_GUILD_gather')
        self.assertIn('TEST_GUILD_Preemptive_Gather', gather['watch'])

    def test_a_tutorial_is_taken_by_the_cue_that_makes_its_mission_and_ends_by_its_step_counter(self):
        entry = annotated(MORE)['tutorial:tutorial_test']
        self.assertEqual((entry['offer'], entry['accept'], entry['test']), ('Trigger', 'Tutorial', 'chain'))
        self.assertNotIn('AcceptMission', entry['watch'])           # inside an instantiated cue: its static state never moves
        listener = {'kind': 'tutorial', 'script': 'Tutorial_test', 'holder': 'Start', 'step': 'Index', 'steps': 'SignalList'}
        self.assertEqual(entry['listen'], [listener])
        self.assertEqual(entry['values'], {'Tutorial_test.Index': '@md.Tutorial_test.Start.$Index'})
        self.assertEqual(entry['end_marks'], [['event:Tutorial_test tutorialcompleted']])
        self.assertIn(['event:Tutorial_test aborted'], entry['fail_marks'])
        self.assertIn('tutorialcompleted', entry['how_it_ends'])

    def test_a_tutorial_whose_offer_is_never_made_is_not_tested(self):
        never = TUTORIAL.replace('<check_value value="player.computer"/>', '<check_value value="false" comment="unimplemented"/>')
        with tempfile.TemporaryDirectory() as folder:
            root = game(folder)
            (root / 'base/md/tutorial_test.xml').write_text(never)
            entries = [dict(entry) for entry in MORE if entry['id'] == 'tutorial:tutorial_test']
            with mock.patch.dict(chains.mission_chain_ends.VERIFIED, {}, clear=True):
                chains.annotate(entries, root)
        self.assertEqual(entries[0]['test'], '-')
        self.assertIn('never made', entries[0]['how_it_ends'])
        self.assertEqual(sweep.chain_entries(entries, ('tutorial',)), [])

    def test_library_cues_are_walked_but_never_watched_and_a_verified_root_reads_the_running_copy(self):
        entry = annotated(MORE)['plot:crisis_test']
        self.assertNotIn('Ch1_Threat', entry['watch'])               # a library's cues: copies under the cue that runs it
        self.assertNotIn('TriggerCrisis', entry['watch'])
        with tempfile.TemporaryDirectory() as folder:
            nodes = chains._tree(chains.parse(game(folder) / 'base/md/crisis_test.xml'))
        readable = {node.name: node.observable for node in nodes}
        self.assertEqual(readable, {'StaticData': True, 'Start': False, 'Ch1_Threat': False, 'TriggerCrisis': False})
        entry = annotated(MORE, MADE_UP_ENDS)['plot:crisis_test']
        self.assertEqual(entry['watch'], ['FactionLogic.Copy'])
        self.assertEqual(entry['end_marks'], [['value:Crisis.Restart set']])
        self.assertEqual(entry['how_it_ends'], 'the copy sets $RestartOfferTime')

    def test_verified_ends_add_their_cues_and_name_other_scripts(self):
        entry = annotated(ENTRIES, MADE_UP_ENDS)['plot:story_test']
        self.assertEqual(entry['end_marks'], [['Story_Test.Ch2_Next cancelled', 'value:Test.Done set']])
        self.assertEqual(entry['fail_marks'], [['Story_Test.Start cancelled']])
        self.assertIn('Ch3_Hidden_Step', entry['watch'])            # the verified watch, beyond the analysis's list
        self.assertIn('Other_Script.Milestone', entry['watch'])     # a mark's cue of another script, qualified
        self.assertEqual(chains.entry_cues(entry)[-1], 'Other_Script.Milestone')
        self.assertEqual(entry['ends'], 'Story_Test.Ch2_Next cancelled and value:Test.Done set')

    def test_a_dlc_diff_adds_its_cues_under_the_cue_it_selects(self):
        entry = annotated(MORE)['plot:story_patched']
        self.assertIn('Ch4_Added', entry['watch'])                  # under Start: a chapter at depth 1

    def test_other_families_get_their_how_it_ends_too(self):
        entry = annotated(MORE)['generic:gm']
        self.assertIn('MT_REAL end=completed', entry['how_it_ends'])

    def test_a_plot_is_rooted_at_the_catalogues_root_and_the_hq_plots_phases_are_chapters(self):
        rooted = annotated([HQ_ENTRY])['plot:mentor_test']
        self.assertEqual(rooted['watch'][0], 'Start')                       # not the side cue before it
        for phase in ('Phase_First', 'Phase_Second', 'Phase_First_Step'):
            self.assertIn(phase, rooted['watch'])
            self.assertIn(['Mentor_Test.%s active|complete' % phase], rooted['begin_marks'])
        self.assertNotIn('RM_Test_StartMission', rooted['watch'])         # instantiated: never read
        # without the catalogue's root (or with one the watch cannot read) the top cues lead in document order
        unrooted = annotated([dict(HQ_ENTRY, root=None)])['plot:mentor_test']
        self.assertEqual(unrooted['watch'][0], 'Side_Cue')
        hidden = annotated([dict(HQ_ENTRY, root='RM_Test_StartMission')])['plot:mentor_test']
        self.assertEqual(hidden['watch'][0], 'Side_Cue')
        # a phase begun is the plot begun; a later chapter (a part of it here) is progress
        base = rows('Mentor_Test.Start complete p 10.0', 'Mentor_Test.Phase_First waiting p 10.0')
        begun = rows('Mentor_Test.Phase_First complete p 40.0')
        self.assertEqual(chains.judge([rooted], [base + begun])['plot:mentor_test']['level'], 'started')
        later = begun + rows('Mentor_Test.Phase_First_Step complete p 70.0')
        self.assertEqual(chains.judge([rooted], [base + later])['plot:mentor_test']['level'], 'progress')
        # no verified end: the analysis's guess, the last phase, and it says so (the stock plot's end is verified)
        self.assertEqual((rooted['end_marks'], rooted['how_it_ends']),
                         ([['Mentor_Test.Phase_Second complete']], chains.UNVERIFIED))

    def test_an_entry_with_its_own_watch_list_gets_its_verified_ends_and_keeps_its_fields(self):
        entry = dict(RESEARCH_ENTRY)
        with mock.patch.dict(chains.mission_chain_ends.VERIFIED, RESEARCH_ENDS, clear=True):
            chains.annotate_own([entry])
        # its own watch list whole, its root first, and the cue a mark of another script names
        self.assertEqual(entry['watch'], ['RM_Test', 'RM_Test_Mission', 'RM_Test_Delivered', 'Other_Script.Step'])
        self.assertEqual((entry['begins'], entry['take'], entry['test'], entry['md_script']),
                         ('once Phase_Second is done', 'start the research', 'watch', 'Mentor_Test'))
        self.assertEqual(entry['begin_marks'], [['value:RM_Test.Mission set']])
        self.assertEqual(entry['end_marks'], [['value:RM_Test.Precursor set']])
        self.assertEqual(entry['end_cue'], 'RM_Test_Delivered')            # the cue that ends it, though a value is read
        self.assertEqual(entry['how_it_ends'], 'the delivery gives the precursor')
        root = ET.fromstring(chains.watch_md([entry]).split('\n', 2)[2])
        exacts = [setter.get('exact') for setter in root.iter('set_value') if setter.get('name') == '$text']
        self.assertIn("'%s'.[@md.Mentor_Test.RM_Test.hasmission]", exacts)
        # the delivery gives the precursor and cancels the mission's branch in the same pass: the end
        base = rows('Mentor_Test.RM_Test complete p 10.0', 'value:RM_Test.Precursor 0 p 10.0')
        done = rows('value:RM_Test.Mission 1 p 40.0', 'Mentor_Test.RM_Test_Mission cancelled p 70.0',
                    'value:RM_Test.Precursor 1 p 70.0')
        result = chains.judge([entry], [base + done])['plot:mentor_test:RM_Test']
        self.assertEqual((result['level'], result['end']), ('completed', 'completed'))
        # researched before the save: the branch cancelled in the session (onfail) is no end
        researched = rows('Mentor_Test.RM_Test complete p 10.0', 'value:RM_Test.Precursor 1 p 10.0',
                          'Mentor_Test.RM_Test_Mission cancelled p 40.0')
        self.assertIsNone(chains.judge([entry], [researched])['plot:mentor_test:RM_Test']['end'])


class WatchTests(unittest.TestCase):
    def test_every_cue_is_watched_once_and_the_file_is_md_xml(self):
        entries = list(annotated().values())
        entries.append(dict(entries[0], id='plot:again'))      # a second entry with the same cues
        text = chains.watch_md(entries)
        root = ET.fromstring(text.split('\n', 2)[2])           # past the declaration and the comment
        self.assertEqual(root.get('name'), chains.SCRIPT)
        rows = [row.get('text') for row in root.iter('debug_text') if 'MT_CHAIN cue=' in row.get('text')]
        self.assertEqual(len(rows), len(chains.watched_cues(entries)))
        self.assertEqual(len(rows), len(set(rows)))
        self.assertIn("MT_CHAIN cue=Story_Test.Ch1_Accepted state=%s", '\n'.join(rows))
        reads = [s.get('exact') for s in root.iter('set_value') if s.get('name') == '$state']
        self.assertIn('@md.Story_Test.Ch1_Accepted.state', reads)
        self.assertNotIn(".{'", text)                           # MD tables take no string keys: one variable per cue
        names = [cue.get('name') for cue in root.iter('cue')] + [library.get('name') for library in root.iter('library')]
        self.assertEqual(len(names), len(set(names)))

    def test_values_and_listeners_are_in_the_watch(self):
        entries = list(annotated(ENTRIES + MORE, MADE_UP_ENDS).values())
        text = chains.watch_md(entries)
        root = ET.fromstring(text.split('\n', 2)[2])
        exacts = [setter.get('exact') for setter in root.iter('set_value') if setter.get('name') == '$text']
        self.assertIn("'%s'.[@md.Story_Test.Start.$Done]", exacts)
        self.assertIn("'%s'.[@md.Tutorial_test.Start.$Index]", exacts)
        listeners = [cue for cue in root.iter('cue') if cue.get('instantiate') == 'true' and cue.get('name') != 'Watch']
        conditions = {cue.get('name'): ET.tostring(cue.find('conditions'), encoding='unicode') for cue in listeners}
        self.assertIn('md.Tutorial_test.Cleanup', conditions['Tutorial_End_Tutorial_test'])
        for event, cue in (('Offered', 'Register_Thread'), ('Accepted', 'Thread_Accepted'), ('Ended', 'Cleanup_Thread')):
            self.assertIn('md.X4Ep1_Guild_Test.%s' % cue, conditions['Thread_%s_X4Ep1_Guild_Test' % event])
        self.assertEqual(sum(1 for name in conditions if name.startswith('Thread_Ended_')), 1)   # one manager, once
        self.assertTrue(any("'boarded_object'" in condition for condition in conditions.values()))
        tutorial = next(cue for cue in listeners if cue.get('name') == 'Tutorial_End_Tutorial_test')
        reads = [setter.get('exact') for setter in tutorial.iter('set_value')]
        self.assertIn('@md.Tutorial_test.Start.$SignalList.count', reads)

    def test_the_plan_takes_offers_and_plays_and_every_client_looks_at_the_end(self):
        plans, end = chains.plan(2, 2, 1800, ['plot', 'think'])
        own = plans[1]
        self.assertIn((60, 'offers_mark'), own)
        self.assertEqual([e for e in own if e[1] == 'chain_take'][0], (120, 'chain_take', 'plot', 'think'))
        self.assertEqual(len([e for e in own if e[1] == 'chain_take']), 3)
        self.assertIn((150, 'bot', 1800), own)
        self.assertFalse(any(e[1] in ('chain_take', 'bot') for e in plans[0]))
        for plan in plans:
            self.assertIn((end - 30, 'own_look'), plan)
            self.assertIn((31, 'god', 1), plan)

    @unittest.skipUnless(os.environ.get('X4LAN_MD_XSD') == '1', 'the stock md.xsd takes about two minutes to compile: X4LAN_MD_XSD=1')
    def test_the_watch_md_is_valid_md(self):
        xsd = X4RE / 'gamescripts/cats/08/libraries/md.xsd'
        if not xsd.exists():
            self.skipTest('x4-re md.xsd not at hand')
        from lxml import etree
        schema = etree.XMLSchema(etree.parse(str(xsd)))
        made_up = chains.watch_md(list(annotated(ENTRIES + MORE, MADE_UP_ENDS).values()))
        documents = {'made-up entries': made_up}
        if (GAMEDATA / 'base/md').is_dir():
            documents['the stock catalogue'] = chains.watch_md(stock_entries())
        for what, text in documents.items():
            document = etree.fromstring(text.encode('utf-8'))
            self.assertTrue(schema.validate(document), '%s: %s' % (what, schema.error_log))


def rows(*items):
    return [tuple(item.split()) for item in items]


class JudgeTests(unittest.TestCase):
    def test_levels_come_from_changes_after_the_baseline(self):
        entry = annotated()['plot:story_test']
        mine = rows('Story_Test.Start active p 10.0', 'Story_Test.Ch1_Intro waiting p 10.0',
                    'Story_Test.Ch1_Create_Offer active p 40.0', 'Story_Test.Ch1_Accepted complete p 60.0',
                    'Story_Test.Ch1_Intro active p 61.0', 'Story_Test.Ch2_Next active p 90.0', 'Story_Test.Ch2_Next complete p 120.0')
        result = chains.judge([entry], [mine, list(mine)])['plot:story_test']
        self.assertEqual(result['level'], 'completed')
        self.assertEqual(chains.verdicts([entry], {'plot:story_test': result})['plot:story_test'], 'pass')
        result = chains.judge([entry], [mine[:4]])['plot:story_test']
        self.assertEqual(result['level'], 'accepted')
        result = chains.judge([entry], [mine[:2]])['plot:story_test']
        self.assertEqual(result['level'], 'generated')

    def test_another_clients_other_rows_fail_the_entry(self):
        entry = annotated()['plot:story_test']
        mine = rows('Story_Test.Start active p 10.0', 'Story_Test.Ch1_Create_Offer active p 40.0')
        theirs = rows('Story_Test.Start active p 10.0')
        results = chains.judge([entry], [mine, theirs])
        self.assertIn('client 2 logged other rows for it', results['plot:story_test']['notes'])
        self.assertTrue(chains.verdicts([entry], results)['plot:story_test'].startswith('FAIL'))

    def test_the_rows_are_read_from_a_log(self):
        with tempfile.TemporaryDirectory() as folder:
            log = Path(folder) / 'c1.log'
            log.write_text('x\n[X4LAN] MT_CHAIN cue=Story_Test.Start state=active player=0x1 time=12.5\n', encoding='utf-8')
            self.assertEqual(chains.read_rows(log), [('Story_Test.Start', 'active', '0x1', '12.5')])

    def test_a_plot_ends_by_all_marks_of_a_way_and_fails_by_its_fail_marks(self):
        entry = annotated(ENTRIES, MADE_UP_ENDS)['plot:story_test']
        base = rows('Story_Test.Start complete p 10.0', 'Story_Test.Ch2_Next complete p 10.0', 'value:Test.Done null p 10.0')
        cancelled = rows('Story_Test.Ch2_Next cancelled p 50.0')
        done = rows('value:Test.Done 1 p 51.0')
        self.assertNotEqual(chains.judge([entry], [base + cancelled])['plot:story_test']['level'], 'completed')
        result = chains.judge([entry], [base + cancelled + done])['plot:story_test']
        self.assertEqual((result['level'], result['end']), ('completed', 'completed'))
        self.assertIn('ended: completed', result['notes'])
        failed = chains.judge([entry], [base + cancelled + done + rows('Story_Test.Start cancelled p 60.0')])['plot:story_test']
        self.assertEqual(failed['end'], 'failed')               # a fail way wins: not completed
        self.assertNotEqual(failed['level'], 'completed')
        self.assertTrue(any(note.startswith('ended: failed') for note in failed['notes']))

    def test_an_end_already_reached_in_the_save_is_not_this_sessions(self):
        entry = annotated(ENTRIES, MADE_UP_ENDS)['plot:story_test']
        mine = rows('Story_Test.Start complete p 10.0', 'Story_Test.Ch2_Next cancelled p 10.0', 'value:Test.Done 1 p 10.0',
                    'Story_Test.Ch1_Intro active p 30.0')
        result = chains.judge([entry], [mine])['plot:story_test']
        self.assertNotEqual(result['level'], 'completed')
        self.assertIsNone(result['end'])

    def test_a_progress_mark_of_another_script_moves_it(self):
        entry = annotated(ENTRIES, MADE_UP_ENDS)['plot:story_test']
        mine = rows('Story_Test.Start complete p 10.0', 'Other_Script.Milestone waiting p 10.0',
                    'Other_Script.Milestone complete p 40.0')
        self.assertEqual(chains.judge([entry], [mine])['plot:story_test']['level'], 'progress')

    def test_a_tutorial_completes_past_its_last_step_and_an_abort_is_no_completion(self):
        entry = annotated(MORE)['tutorial:tutorial_test']
        base = rows('Tutorial_test.Start complete p 10.0', 'Tutorial_test.Trigger complete p 10.0',
                    'Tutorial_test.Tutorial waiting p 10.0', 'value:Tutorial_test.Index null p 10.0')
        played = rows('Tutorial_test.Tutorial complete p 40.0', 'value:Tutorial_test.Index 1 p 43.0',
                      'value:Tutorial_test.Index 2 p 60.0')
        self.assertEqual(chains.judge([entry], [base + played[:1]])['tutorial:tutorial_test']['level'], 'accepted')
        self.assertEqual(chains.judge([entry], [base + played])['tutorial:tutorial_test']['level'], 'progress')
        ended = rows('event:Tutorial_test tutorialcompleted p 90.0', 'Tutorial_test.Tutorial disabled p 90.0')
        result = chains.judge([entry], [base + played + ended])['tutorial:tutorial_test']
        self.assertEqual((result['level'], result['end']), ('completed', 'completed'))
        aborted = chains.judge([entry], [base + played + rows('event:Tutorial_test aborted p 90.0')])['tutorial:tutorial_test']
        self.assertEqual((aborted['level'], aborted['end']), ('progress', 'aborted'))

    def test_a_guild_thread_is_offered_accepted_played_and_completed_by_its_own_thread_row(self):
        entry = annotated(MORE)['guild:x4ep1_guild_test:TEST_GUILD_Haul']
        thread = 'thread:$TEST_GUILD_haul'
        base = rows('X4Ep1_Guild_Test.TEST_GUILD complete p 10.0', 'value:TEST_GUILD.Subscription null p 10.0')

        def level(*more):
            return chains.judge([entry], [base + rows(*more)])['guild:x4ep1_guild_test:TEST_GUILD_Haul']
        self.assertEqual(level()['level'], 'generated')
        self.assertEqual(level(thread + ' offered p 30.0')['level'], 'started')
        self.assertEqual(level(thread + ' offered p 30.0', thread + ' accepted p 40.0')['level'], 'accepted')
        # the thread poll: 0 submissions ended when it starts running, then 1
        played = (thread + ' offered p 30.0', thread + ' accepted p 40.0', thread + ' 0 p 42.0', thread + ' 1 p 60.0')
        self.assertEqual(level(*played)['level'], 'progress')
        self.assertEqual(level(*played, 'thread:$OTHER_thread completed p 70.0')['level'], 'progress')   # another thread
        result = level(*played, thread + ' completed p 80.0')
        self.assertEqual((result['level'], result['end']), ('completed', 'completed'))
        failed = level(*played, thread + ' failed p 80.0')
        self.assertEqual((failed['level'], failed['end']), ('progress', 'failed'))

    def test_no_generic_mission_and_no_other_thread_moves_a_guild_thread(self):
        entry = annotated(MORE)['guild:x4ep1_guild_test:TEST_GUILD_Haul']
        thread = 'thread:$TEST_GUILD_haul'
        base = rows('X4Ep1_Guild_Test.TEST_GUILD complete p 10.0', 'value:TEST_GUILD.Subscription null p 10.0')

        def judged(*more):
            return chains.judge([entry], [base + rows(*more)])['guild:x4ep1_guild_test:TEST_GUILD_Haul']
        self.assertNotIn('real completed', entry['progress_marks'])
        self.assertEqual(entry['progress_marks'], [thread + ' rose'])
        # an unrelated generic mission completed, the guild subscribed, another thread played: still only generated
        unrelated = judged('real completed p 40.0', 'value:TEST_GUILD.Subscription 1 p 41.0',
                           'thread:$OTHER_thread 0 p 42.0', 'thread:$OTHER_thread 2 p 50.0')
        self.assertEqual((unrelated['level'], unrelated['end']), ('generated', None))
        # the thread was running in the save with 2 submissions done: a poll that logs it again is no progress
        saved = base + rows(thread + ' 2 p 10.0')
        again = chains.judge([entry], [saved + rows(thread + ' 2 p 40.0')])['guild:x4ep1_guild_test:TEST_GUILD_Haul']
        self.assertEqual(again['level'], 'generated')
        moved = chains.judge([entry], [saved + rows(thread + ' 2 p 40.0', thread + ' 3 p 70.0')])
        self.assertEqual(moved['guild:x4ep1_guild_test:TEST_GUILD_Haul']['level'], 'progress')
        # its first submission ended within one poll of the accept: 'accepted' then 1 is a rise too
        quick = judged(thread + ' accepted p 40.0', thread + ' 1 p 43.0')
        self.assertEqual(quick['level'], 'progress')

    def test_a_running_threads_poll_row_is_its_submissions_ended(self):
        line = ('[X4LAN] MT_CHAIN_THREAD thread=$T event=progress active=1 failed=0 interrupted=0 completed=2 '
                'failedmissions=1 player=0x1 time=9.0')
        self.assertEqual(chains.parse_row(line), ('thread:$T', '3', '0x1', '9.0'))
        entry = annotated(MORE)['guild:x4ep1_guild_test:TEST_GUILD_Haul']
        text = chains.watch_md([entry])
        root = ET.fromstring(text.split('\n', 2)[2])
        loops = [loop.get('in') for loop in root.iter('do_for_each')]
        self.assertIn('@md.X4Ep1_Guild_Test.Start.$ActiveThreads', loops)
        rows_text = [row.get('text') for row in root.iter('debug_text') if 'event=progress' in row.get('text')]
        self.assertEqual(len(rows_text), 1)
        self.assertIn('@$thread.$CompletedMissions, @$thread.$FailedMissions', rows_text[0])

    def test_a_thread_row_says_what_became_of_the_thread(self):
        line = '[X4LAN] MT_CHAIN_THREAD thread=$T event=%s active=%s failed=%s interrupted=%s completed=%s failedmissions=%s player=0x1 time=9.0'
        cases = {('ended', '1', 'null', 'null', '2', '0'): 'completed', ('ended', '1', '0', '0', '1', '1'): 'failed',
                 ('ended', '1', '1', 'null', '0', '1'): 'aborted', ('ended', '0', '1', '1', '0', '0'): 'replaced',
                 ('ended', '0', 'null', 'null', '0', '0'): 'expired', ('ended', '1', 'null', 'null', '0', '0'): 'ended',
                 ('offered', '0', '0', '0', '0', '0'): 'offered', ('accepted', '1', '0', '0', '0', '0'): 'accepted'}
        for fields, word in cases.items():
            self.assertEqual(chains.parse_row(line % fields), ('thread:$T', word, '0x1', '9.0'), fields)

    def test_every_row_kind_is_read(self):
        lines = {"[X4LAN] MT_CHAIN_VALUE key=Crisis.Restart value=432000.5 player=0x1 time=9.0": ('value:Crisis.Restart', '432000.5'),
                 "[X4LAN] MT_CHAIN_EVENT key=Boarding event=boarded detail=0x2 ship player=0x1 time=9.0": ('event:Boarding', 'boarded'),
                 "[X4LAN] MT_REAL end=completed name=Clear the area reward=5000 player=0x1 money=7 time=9.0": ('real', 'completed'),
                 "[X4LAN] MT_CHAIN cue=Story_X.Start state=complete player=0x1 time=9.0": ('Story_X.Start', 'complete')}
        for line, (key, state) in lines.items():
            self.assertEqual(chains.parse_row(line), (key, state, '0x1', '9.0'))
        self.assertIsNone(chains.parse_row('[X4LAN] MT_BOT mission=1'))

    def test_a_crisis_is_judged_from_the_running_copys_values(self):
        entry = annotated(MORE, MADE_UP_ENDS)['plot:crisis_test']
        base = rows('FactionLogic.Copy complete p 10.0', 'value:Crisis.Restart null p 10.0', 'value:Crisis.Invasions null p 10.0')
        result = chains.judge([entry], [base + rows('value:Crisis.Invasions 1 p 40.0')])['plot:crisis_test']
        self.assertEqual(result['level'], 'started')
        result = chains.judge([entry], [base + rows('value:Crisis.Invasions 3 p 40.0', 'value:Crisis.Restart 432000 p 90.0')])['plot:crisis_test']
        self.assertEqual(result['level'], 'completed')
        result = chains.judge([entry], [base + rows('FactionLogic.Copy cancelled p 40.0')])['plot:crisis_test']
        self.assertEqual(result['end'], 'failed')

    def test_emergent_ends_by_events_rising_and_falling_values(self):
        entry = {'id': 'emergent:x', 'family': 'emergent', 'md_script': 'X', 'watch': [], 'values': {'X.Hired': '@stat.x', 'X.Open': '@md.$X.count'},
                 'listen': [{'kind': 'event', 'key': 'X', 'event': 'created', 'condition': '<event_x/>'}],
                 'begin_marks': [['event:X created']], 'take_marks': [], 'progress_marks': ['value:X.Hired rose'],
                 'end_marks': [['event:X created', 'value:X.Open fell']], 'fail_marks': [['event:X failed']]}
        base = rows('Watch.Ran complete p 10.0', 'value:X.Hired 2 p 10.0', 'value:X.Open 1 p 10.0')

        def judged(*more):
            return chains.judge([entry], [base + rows(*more)])['emergent:x']
        self.assertEqual(judged()['level'], 'generated')         # no static root: the mechanism runs where the watch ran
        self.assertEqual(judged('event:X created p 30.0', 'value:X.Open 2 p 31.0')['level'], 'started')
        self.assertEqual(judged('event:X created p 30.0', 'value:X.Hired 3 p 31.0')['level'], 'progress')
        self.assertEqual(judged('event:X created p 30.0', 'value:X.Hired 1 p 31.0')['level'], 'started')    # fell: no rise
        self.assertEqual(judged('event:X created p 30.0', 'value:X.Open 2 p 31.0', 'value:X.Open 1 p 60.0')['level'], 'completed')
        self.assertEqual(judged('event:X created p 30.0', 'event:X failed p 60.0')['end'], 'failed')

    def test_an_end_that_cannot_tell_a_completion_is_ended_in_order_and_open(self):
        entry = {'id': 'emergent:y', 'family': 'emergent', 'md_script': 'Y', 'watch': [], 'values': {'Y.Open': '@md.$Y.count'},
                 'listen': [{'kind': 'event', 'key': 'Y', 'event': 'made', 'condition': '<event_y/>'}],
                 'begin_marks': [['event:Y made']], 'take_marks': [], 'progress_marks': [], 'fail_marks': [],
                 'end_marks': [['event:Y made', 'value:Y.Open fell']], 'end_word': 'ended', 'ordered': True}
        base = rows('Watch.Ran complete p 10.0', 'value:Y.Open 3 p 10.0')

        def judged(*more):
            return chains.judge([entry], [base + rows(*more)])['emergent:y']
        # a mission of the save left before one was made: no end
        self.assertEqual(judged('value:Y.Open 2 p 30.0', 'event:Y made p 40.0', 'value:Y.Open 3 p 41.0')['end'], None)
        result = judged('event:Y made p 40.0', 'value:Y.Open 4 p 41.0', 'value:Y.Open 3 p 70.0')
        self.assertEqual((result['level'], result['end']), ('progress', 'ended'))       # never 'completed'
        self.assertIn('ended: ended', result['notes'])
        self.assertEqual(chains.verdicts([entry], {'emergent:y': result})['emergent:y'], 'open: ended ended')

    def test_a_flag_that_falls_is_fell_and_a_rise_needs_a_row_before(self):
        self.assertTrue(chains._state_matches('0', 'fell', '1'))
        self.assertTrue(chains._state_matches('false', 'fell', 'true'))
        self.assertFalse(chains._state_matches('false', 'fell', 'false'))
        self.assertFalse(chains._state_matches('0', 'fell', None))               # the first row falls from nothing
        self.assertTrue(chains._state_matches('1', 'rose', 'accepted'))
        self.assertFalse(chains._state_matches('0', 'rose', 'accepted'))
        self.assertFalse(chains._state_matches('2', 'rose', None))

    def test_a_failed_end_is_an_open_verdict_and_the_ledger_keeps_it(self):
        entry = annotated(ENTRIES, MADE_UP_ENDS)['plot:story_test']
        mine = rows('Story_Test.Start complete p 10.0', 'Story_Test.Start cancelled p 60.0')
        results = chains.judge([entry], [mine])
        self.assertEqual(results['plot:story_test']['end'], 'failed')
        verdict = chains.verdicts([entry], results)['plot:story_test']
        self.assertEqual(verdict, 'open: ended failed')
        shaped = {('plot:story_test', 2): {'level': results['plot:story_test']['level'], 'end': 'failed', 'notes': [],
                                           'errors': 0}}
        ledger = sweep.record({'missions': {}, 'starts': {}}, 'w', 'r', shaped, {('plot:story_test', 2): verdict}, False,
                              levels=chains.LEVELS)
        run = ledger['missions']['plot:story_test']['2']['runs'][-1]
        self.assertEqual((run['end'], run['verdict']), ('failed', 'open: ended failed'))

    def test_the_ledger_ranks_a_chains_accepted_above_its_started(self):
        ledger = {'missions': {}, 'starts': {}}
        for level in ('accepted', 'started'):
            shaped = {('plot:x', 1): {'level': level, 'end': None, 'notes': [], 'errors': 0}}
            sweep.record(ledger, 'w', level, shaped, {('plot:x', 1): 'pass'}, False, levels=chains.LEVELS)
        self.assertEqual(ledger['missions']['plot:x']['1']['best'], 'accepted')
        self.assertEqual(chains.LEVELS.index('started') + 1, chains.LEVELS.index('accepted'))


def stock_catalog():
    """tools/dev/mission_catalog.py, as the sweep imports it (mission_chains put tools/dev on the path)."""
    import importlib
    return importlib.import_module('mission_catalog')


def stock_entries(built=None):
    """The chain entries of the real catalogue (of `built`, a mission_catalog.build of the stock game data)."""
    built = built or stock_catalog().build(GAMEDATA)
    return [entry for entry in built['missions'] if entry['family'] in chains.FAMILIES]


def stock_cues(gamedata):
    """{script: {cue: (static, instantiating)}} of the stock MD (base and DLCs, the cues their diffs add): static is a
    cue the watch can read from outside (not in a library, not instantiated, not inside an instantiated cue),
    instantiating one whose signals make instances (instantiated itself, not inside a library or an instance). Written
    apart from mission_chains' own walk, so that a slip there does not hide here."""
    out = {}
    by_stem = {}
    diffs = []
    for path in sorted(gamedata.glob('*/md/*.xml')):
        root = ET.parse(path).getroot()
        if root.tag == 'mdscript':
            by_stem.setdefault(path.stem, root.get('name'))
            table = out.setdefault(root.get('name'), {})
            _walk(root.find('cues'), table, False, False)
        elif root.tag == 'diff':
            diffs.append((path.stem, root))
    for stem, diff in diffs:
        table = out.setdefault(by_stem.get(stem, stem), {})
        for add in diff.iter('add'):
            target = re.match(r"^//(?:cue|library)\[@name='([^']+)'\]/cues$", add.get('sel') or '')
            if target and target.group(1) in table:
                static, _ = table[target.group(1)]
                _walk(add, table, not static, False)
    return out


def _walk(container, table, hidden, under_instance):
    for element in (container if container is not None else []):
        if element.tag not in ('cue', 'library'):
            continue
        inside_library = hidden or element.tag == 'library'
        instantiated = element.get('instantiate') == 'true'
        reachable = not (inside_library or under_instance)
        table[element.get('name')] = (reachable and not instantiated, reachable and instantiated)
        _walk(element.find('cues'), table, inside_library, under_instance or instantiated)


@unittest.skipUnless((GAMEDATA / 'base/md').is_dir(), 'no unpacked stock game data (X4LAN_GAMEDATA)')
class StockScriptTests(unittest.TestCase):
    """The real catalogue's chain entries against the stock scripts of this PC's game data."""

    @classmethod
    def setUpClass(cls):
        cls.catalog = stock_catalog()
        built = cls.catalog.build(GAMEDATA)
        cls.entries = {entry['id']: entry for entry in stock_entries(built)}
        cls.ids = {entry['id'] for entry in built['missions']}
        cls.excluded = {row['id']: row for row in built['excluded']}
        cls.cues = stock_cues(GAMEDATA)
        cls.watch = chains.watch_md(list(cls.entries.values()))

    def cue(self, qualified):
        script, _, name = qualified.partition('.')
        return self.cues.get(script, {}).get(name)

    def assert_excluded(self, entry_id, why):
        """An id the catalogue leaves out: no entry, but a row of its EXCLUDED table with the reason (not silently
        dropped), answering for the id RENAMED to nothing."""
        self.assertNotIn(entry_id, self.ids)
        self.assertIn(entry_id, self.excluded)
        self.assertIn(why, self.excluded[entry_id]['why'])
        self.assertEqual(self.catalog.RENAMED.get(entry_id), ())
        self.assertIn(entry_id, self.excluded[entry_id].get('was', []))

    def test_every_watched_cue_is_a_static_cue_of_the_stock_scripts(self):
        wrong = []
        for entry in self.entries.values():
            for qualified in chains.entry_cues(entry):
                found = self.cue(qualified)
                if not found or not found[0]:
                    wrong.append('%s: %s %s' % (entry['id'], qualified, 'missing' if not found else 'not readable from outside'))
        self.assertEqual(wrong, [])

    def test_every_cue_the_watch_md_hears_or_reads_is_in_the_stock_scripts(self):
        root = ET.fromstring(self.watch.split('\n', 2)[2])
        wrong = []
        for listener in root.iter('cue'):
            conditions = listener.find('conditions')
            for event in (conditions.iter() if conditions is not None else []):
                named = re.fullmatch(r'md\.(\w+)\.(\w+)', event.get('cue') or '')
                if not named:
                    continue
                found = self.cue(named.group(1) + '.' + named.group(2))
                # a completion must be a static cue's; a signal may go to an instantiating cue (each signal one instance)
                readable = found and (found[0] or (event.tag == 'event_cue_signalled' and found[1]))
                if not readable:
                    wrong.append('%s %s' % (event.tag, event.get('cue')))
        for setter in root.iter('set_value'):
            for script, name in re.findall(r'md\.(\w+)\.(\w+)\.', setter.get('exact') or ''):
                found = self.cue(script + '.' + name)
                if not found or not found[0]:
                    wrong.append('read %s.%s' % (script, name))
        self.assertEqual(wrong, [])

    def test_every_chain_entry_has_an_end_or_says_why_not(self):
        # without an end of its own in 9.00, and why: a mission leak's mission is a generic mission (gm: entries)
        no_end = {'emergent:signal_leaks': 'no end of its own'}
        missing = [entry['id'] for entry in self.entries.values() if not entry.get('end_marks') and entry['id'] not in no_end]
        self.assertEqual(missing, [])
        guessed = [entry['id'] for entry in self.entries.values() if entry['how_it_ends'] == chains.UNVERIFIED]
        self.assertEqual(guessed, [])
        for entry_id, why in no_end.items():
            self.assertIn(why, self.entries[entry_id]['how_it_ends'].lower())
        # the hint manager and the two sources nothing in the stock game starts are no entries: the catalogue leaves
        # them out and says why
        for entry_id, why in (('tutorial:tutorial_global', 'no offer and no mission'),
                              ('emergent:we_distress_call', 'no stock script signals'),
                              ('emergent:showcases', 'no stock script signals')):
            self.assert_excluded(entry_id, why)
        for entry in self.entries.values():
            if entry['family'] in ('plot', 'emergent'):
                self.assertIn(entry['id'], chains.mission_chain_ends.VERIFIED)
            if entry['family'] == 'guild':
                self.assertTrue(entry['thread'], entry['id'])
                self.assertEqual(entry['end_marks'], [['thread:%s completed' % entry['thread']]])
            if entry['family'] == 'tutorial':
                self.assertEqual([listener['kind'] for listener in entry['listen']], ['tutorial'], entry['id'])
        # an end read for an id the catalogue renamed or left out would be watched by nothing
        stale = [entry_id for entry_id in chains.mission_chain_ends.VERIFIED if entry_id not in self.entries]
        self.assertEqual(stale, [])

    def test_every_renamed_id_is_gone_and_names_its_new_entries_or_its_excluded_row(self):
        for old, new_ids in self.catalog.RENAMED.items():
            self.assertNotIn(old, self.ids)
            for new_id in new_ids:
                self.assertIn(new_id, self.ids, old)
            if not new_ids:
                answers = [row['id'] for row in self.excluded.values() if old in row.get('was', [])]
                self.assertTrue(answers, old)

    def test_the_entries_the_playbooks_found_wrong(self):
        crisis = self.entries['plot:crisis_xenon_khaak_combo']
        self.assertEqual(crisis['watch'], ['FactionLogic.XenonFactionLogic_KhaakCrisis'])
        self.assertIn('@md.FactionLogic.XenonFactionLogic_KhaakCrisis.$RestartOfferTime', crisis['values'].values())
        self.assertNotIn('StaticData', crisis['ends'] + crisis['begins'])
        prelude = self.entries['plot:story_boron_prelude']
        self.assertNotIn('BoronTrader', prelude['begins'] + prelude['take'])
        hq = self.entries['plot:story_hq_discovery']
        self.assertNotIn('Force', hq['begins'] + hq['take'] + ' '.join(hq['watch']))
        self.assertEqual(hq['end_marks'], [['Story_HQ_Discovery.Ch3_HQ_Warping complete']])
        self.assertIn('Research_Started', self.entries['plot:story_research_welfare_2']['begins'])
        self.assertNotIn('Ch8_Terraforming_Effects', self.entries['plot:story_terraforming']['ends'])
        covert = self.entries['plot:story_covert_operations']['watch']
        self.assertTrue(any(name.startswith('Ch_4_') for name in covert) and any(name.startswith('Ch_6_') for name in covert))
        diplomacy = self.entries['emergent:diplomacy']
        self.assertNotIn('DalConversation_AgentLocation', diplomacy['begins'])
        self.assertIn('Diplomacy.AgentIntroduction_FinalDebrief complete', diplomacy['ends'])
        for entry_id in ('emergent:guidance', 'plot:terraforming', 'emergent:diplomacy'):
            self.assertNotIn('.Start complete', self.entries[entry_id]['ends'])
        self.assertIn('Terraforming.Terraforming_OceanOfFantasy_MissionComplete', chains.entry_cues(self.entries['plot:terraforming']))

    def test_each_familys_real_end_is_judged_from_its_rows(self):
        # (rows of the save's baseline besides the root's, rows after it): the made-up course of each entry to its end
        cases = {
            'tutorial:tutorial_flight': ([], ['Tutorial_flight.Tutorial complete', 'event:Tutorial_flight tutorialcompleted']),
            'guild:x4ep1_trade_subscriptions:ANTIGONE_GUILD_Remove_Obstacles': (
                [], ['thread:$ANTIGONE_GUILD_remove_obstacles accepted', 'thread:$ANTIGONE_GUILD_remove_obstacles completed']),
            'guild:x4ep1_war_split:SPLIT_VS_ARG_Construct_Defence': (
                [], ['thread:$split_vs_arg_construct_defence offered', 'thread:$split_vs_arg_construct_defence completed']),
            'plot:story_boron': ([], ['Story_Boron.Ch7_FinalDebrief complete', 'Story_Boron.Ch7_FinalDebrief cancelled']),
            'plot:crisis_xenon_khaak_combo': ([], ['value:Crisis.Research 1', 'value:Crisis.RestartOfferTime 432000']),
            'plot:story_research_welfare_2': ([], ['Story_Research_Welfare_2.Research_Started complete',
                                                   'value:Welfare_2.BlueprintAwarded 1']),
            'plot:terraforming': ([], ['Terraforming.Terraforming_OceanOfFantasy_MissionComplete complete']),
            'emergent:boarding': ([], ['event:Boarding created', 'event:Boarding boarded']),
            'emergent:guidance': ([], ['event:Guidance set', 'event:Guidance arrived']),
            # an emergent source ended by a value that rose (emergent:npc_agent's hires stood for it: now EXCLUDED)
            'emergent:gmc_madscientist': (['value:MadArtist.Completed 0'],
                                          ['value:MadArtist.Offered 1', 'value:MadArtist.Mission 1',
                                           'value:MadArtist.Completed 1']),
            'plot:x4ep1_mentor_subscription': (['value:Mentor.ResearchMission 1'], ['value:Mentor.ResearchMission 0']),
            'plot:x4ep1_mentor_subscription:Datavaults': ([], ['X4Ep1_Mentor_Subscriptions.Datavaults_Start complete',
                                                               'X4Ep1_Mentor_Subscriptions.Datavaults_End complete']),
            'plot:x4ep1_mentor_subscription:RM_DeliverResources': ([], ['value:RM_DeliverResources.Mission 1',
                                                                        'event:RM_DeliverResources built']),
            'plot:x4ep1_mentor_subscription:RM_ShipMod': (['value:RM_ShipMod.Precursor 0'],
                                                          ['value:RM_ShipMod.Mission 1', 'value:RM_ShipMod.Precursor 1']),
            'plot:x4ep1_mentor_subscription:RM_Warp_HQ': (
                [], ['X4Ep1_Mentor_Subscriptions.RM_Warp_HQ_Intro_Talkto complete',
                     'X4Ep1_Mentor_Subscriptions.RM_Warp_HQ_Select_Beacon_Selected complete']),
        }
        self.assert_excluded('emergent:npc_agent', 'the agents\' missions are emergent:diplomacy\'s')
        for entry_id, (saved, later) in cases.items():
            entry = self.entries[entry_id]
            roots = chains.entry_cues(entry)[:1]
            mine = rows(*['%s p 10.0' % row for row in [root + ' complete' for root in roots] + saved + ['Other.Cue waiting']])
            mine += rows(*['%s p %d.0' % (row, 30 + 10 * number) for number, row in enumerate(later)])
            result = chains.judge([entry], [mine, list(mine)])[entry_id]
            self.assertEqual((result['level'], result['end']), ('completed', 'completed'), entry_id)
            self.assertEqual(chains.verdicts([entry], {entry_id: result})[entry_id], 'pass')

    def judged(self, entry_id, saved, later):
        """The verdict of the real entry from made-up rows: its root complete and `saved` in the baseline, `later` after."""
        entry = self.entries[entry_id]
        roots = chains.entry_cues(entry)[:1]
        mine = rows(*['%s p 10.0' % row for row in [root + ' complete' for root in roots] + saved + ['Other.Cue waiting']])
        mine += rows(*['%s p %d.0' % (row, 30 + 10 * number) for number, row in enumerate(later)])
        return chains.judge([entry], [mine])[entry_id]

    def test_what_is_not_an_entrys_own_never_moves_it(self):
        unrelated = ['real completed', 'real failed', 'event:Signal_Leaks voice_unlocked', 'thread:$NOT_A_thread 3',
                     'thread:$NOT_A_thread completed']
        for entry_id in ('guild:x4ep1_trade_subscriptions:ANTIGONE_GUILD_Remove_Obstacles',
                         'guild:x4ep1_war_split:SPLIT_VS_ARG_Construct_Defence'):
            result = self.judged(entry_id, [], unrelated)
            self.assertEqual((result['level'], result['end']), ('generated', None), entry_id)
        leaks = self.judged('emergent:signal_leaks', [], unrelated)
        self.assertEqual((leaks['level'], leaks['end']), ('started', None))      # a voice leak unlocked: no more
        self.assertEqual(self.entries['emergent:signal_leaks']['end_marks'], [])
        self.assertEqual(self.entries['emergent:signal_leaks']['fail_marks'], [])
        for entry in self.entries.values():
            marks = [mark for field in ('begin_marks', 'take_marks', 'end_marks', 'fail_marks')
                     for way in entry.get(field, []) for mark in way] + entry.get('progress_marks', [])
            self.assertFalse([mark for mark in marks if mark.startswith('real ')], entry['id'])

    def test_the_hq_plot_ends_only_by_its_own_research_mission(self):
        entry_id = 'plot:x4ep1_mentor_subscription'           # RENAMED from guild:x4ep1_mentor_subscription
        self.assertEqual(self.catalog.RENAMED['guild:x4ep1_mentor_subscription'][0], entry_id)
        flag = 'value:Mentor.ResearchMission'
        # Phase_Research done long ago, its mission gone: research started in the session is no end
        done_before = ['X4Ep1_Mentor_Subscriptions.Phase_Research complete', flag + ' 0']
        result = self.judged(entry_id, done_before, ['X4Ep1_Mentor_Subscriptions.Research_Started complete', flag + ' 0'])
        self.assertNotEqual(result['level'], 'completed')
        self.assertIsNone(result['end'])
        # the mission open in the save, removed by the first research: the end
        result = self.judged(entry_id, ['X4Ep1_Mentor_Subscriptions.Phase_Research complete', flag + ' 1'], [flag + ' 0'])
        self.assertEqual((result['level'], result['end']), ('completed', 'completed'))
        expression = self.entries[entry_id]['values']['Mentor.ResearchMission']
        self.assertIn('Phase_Research.state == cuestate.complete', expression)
        self.assertIn('@md.X4Ep1_Mentor_Subscriptions.Start.$MissionCue.hasmission', expression)

    def test_an_upkeep_end_is_ended_not_completed(self):
        result = self.judged('emergent:upkeep', ['value:Upkeep.Open 3'],
                             ['event:Upkeep made', 'value:Upkeep.Open 4', 'value:Upkeep.Open 3'])
        self.assertEqual((result['level'], result['end']), ('progress', 'ended'))
        before = self.judged('emergent:upkeep', ['value:Upkeep.Open 3'], ['value:Upkeep.Open 2', 'event:Upkeep made'])
        self.assertIsNone(before['end'])                     # the fall came before any mission was made

    def test_the_hq_plot_is_rooted_at_start_and_its_phases_are_its_chapters(self):
        entry = self.entries['plot:x4ep1_mentor_subscription']
        self.assertEqual((entry['root'], entry['watch'][0]), ('Start', 'Start'))    # not the side cue before it
        mentor = 'X4Ep1_Mentor_Subscriptions.'
        for phase in ('Phase_SignalLeak', 'Phase_Boron_HQ_Encounter', 'Phase_Terranborn', 'Phase_Research'):
            self.assertIn(phase, entry['watch'])
            self.assertIn([mentor + phase + ' active|complete'], entry['begin_marks'])
        begun = self.judged(entry['id'], [], [mentor + 'Phase_Boron_HQ_Encounter complete'])
        self.assertEqual(begun['level'], 'started')
        taken = self.judged(entry['id'], [], [mentor + 'Phase_Boron_HQ_Encounter complete',
                                              mentor + 'Phase_Boron_TalkToBoso_Mission complete'])
        self.assertEqual(taken['level'], 'accepted')
        later = self.judged(entry['id'], [], [mentor + 'Phase_Boron_HQ_Encounter complete',
                                              mentor + 'Phase_Boron_TalkToBoso_Mission complete',
                                              mentor + 'Phase_Research complete'])
        self.assertEqual(later['level'], 'progress')

    def test_an_hq_research_mission_ends_by_what_its_end_cue_gives(self):
        mentor = 'X4Ep1_Mentor_Subscriptions.'
        # the cue that makes the mission is instantiated: the watch reads its static parent and the mission's flag
        ship = self.entries['plot:x4ep1_mentor_subscription:RM_ShipMod']
        self.assertEqual(ship['watch'][:2], ['RM_ShipMod', 'RM_ShipMod_Mission'])
        self.assertNotIn('RM_ShipMod_StartMission', ship['watch'])
        self.assertEqual(ship['values']['RM_ShipMod.Mission'], '@md.%sRM_ShipMod.hasmission' % mentor)
        self.assertEqual(ship['end_cue'], 'RM_ShipMod_Delivered')     # the catalogue's end cue, though a value is read
        # researched before the save (a start's research basket): the branch cancelled in the session is no end
        before = self.judged(ship['id'], ['value:RM_ShipMod.Precursor 1'], [mentor + 'RM_ShipMod_Mission cancelled'])
        self.assertIsNone(before['end'])
        # the delivery: the precursor given and the branch cancelled in the same pass
        done = self.judged(ship['id'], ['value:RM_ShipMod.Precursor 0'],
                           ['value:RM_ShipMod.Mission 1', 'value:RM_ShipMod.ItemReceived 1',
                            mentor + 'RM_ShipMod_Mission cancelled', 'value:RM_ShipMod.Precursor 1'])
        self.assertEqual((done['level'], done['end']), ('completed', 'completed'))
        # the storage mission's RML ended with the HQ lost: a failed end, not a completion
        storage = 'plot:x4ep1_mentor_subscription:RM_DeliverResources'
        lost = self.judged(storage, [], ['value:RM_DeliverResources.Mission 1', 'event:RM_DeliverResources lost'])
        self.assertEqual(lost['end'], 'lost')
        listener = self.entries[storage]['listen'][0]
        self.assertIn('md.%sRM_DeliverResources_Expand_End' % mentor, listener['condition'])

    def test_the_never_offered_tutorial_is_left_out_and_ware_values_tolerate_a_missing_dlc(self):
        # its Trigger checks false in 9.00: the catalogue leaves it out (EXCLUDED, with why) instead of an untested entry
        self.assert_excluded('tutorial:tutorial_stations_operations', 'it never offers')
        tutorials = [entry for entry in self.entries.values() if entry['family'] == 'tutorial']
        self.assertEqual([entry['id'] for entry in tutorials if entry['test'] == '-'], [])
        for entry in self.entries.values():
            for key, expression in entry.get('values', {}).items():
                self.assertNotRegex(expression, r'(^|[^@.\w])ware\.', '%s %s' % (entry['id'], key))

    def test_the_watch_md_of_the_catalogue_is_xml_with_unique_names(self):
        root = ET.fromstring(self.watch.split('\n', 2)[2])
        names = [cue.get('name') for cue in root.iter('cue')] + [library.get('name') for library in root.iter('library')]
        self.assertEqual(len(names), len(set(names)))
        polled = [setter.get('exact') for setter in root.iter('set_value') if setter.get('name') == '$state']
        self.assertEqual(len(polled), len(set(polled)))


class SweepWiringTests(unittest.TestCase):
    def test_the_entries_and_the_offer_types_of_a_chains_session(self):
        entries = list(annotated().values())
        picked = sweep.chain_entries(entries, ('plot', 'guild'))
        self.assertEqual(len(picked), 3)
        self.assertEqual(sweep.chain_kinds(picked), ['plot'])
        self.assertEqual(sweep.chain_kinds([e for e in picked if e['test'] == 'watch']), list(chains.TAKE_KINDS))

    def test_a_file_added_to_a_built_overlay_is_in_its_manifest(self):
        import hashlib
        with tempfile.TemporaryDirectory() as folder:
            overlay = Path(folder)
            (overlay / 'x4lane-manifest.json').write_text(json.dumps({'ui/a.lua': 'x'}))
            matrix.add_overlay_file(overlay, 'md/x4lan_chains.xml', '<mdscript/>')
            manifest = json.loads((overlay / 'x4lane-manifest.json').read_text())
            self.assertEqual(manifest['md/x4lan_chains.xml'], hashlib.sha256(b'<mdscript/>').hexdigest())
            self.assertEqual(manifest['ui/a.lua'], 'x')

    def test_the_report_can_print_how_each_entry_ends(self):
        entries = list(annotated(ENTRIES, MADE_UP_ENDS).values())
        ledger = {'missions': {}, 'starts': {}}
        plain = []
        sweep.report(ledger, entries, out=plain.append)
        self.assertFalse(any('ends:' in line for line in plain))
        lines = []
        sweep.report(ledger, entries, out=lines.append, how=True)
        at = next(i for i, line in enumerate(lines) if line.startswith('plot:story_test'))
        self.assertEqual(lines[at + 1].strip(), 'ends: Ch2_Next cancelled by its own last cue, with $Done set')


HARNESS = r'''
  ffi=require('ffi')
  calls={}
  ids={}
  function make_id(decimal) local u=newproxy(true);ids[u]=decimal;return u end
  env={ConvertStringToLuaID=function(d) return make_id(d) end,
       SignalObject=function(o,name,a) calls[#calls+1]='signal:'..tostring(ids[o])..':'..name..':'..tostring(ids[a]) end}
  OFFERS={}
  missions={offers=function() return OFFERS end,missions_now=function() return {} end}
  tools={gate={},C={},env=env,own_slot=1,missions=missions}
  by=X4LAN_UI_REPLAY_CORE.script({{1,'offers_mark'},{2,'chain_take','plot','think'},{3,'chain_take','plot','think'}},0,tools)
  function run(t) local out={};for _,e in ipairs(by[t] or {}) do out[#out+1]=tostring(e.call()) end;return table.concat(out,'|') end
'''


class ChainTakeTests(unittest.TestCase):
    def test_new_offers_of_the_types_are_taken_once_and_others_left(self):
        lua = LuaRuntime(unpack_returned_tuples=True)
        lua.execute((DEV / 'native_gate_ui_replay_core.lua').read_text(encoding='utf-8'))
        lua.execute(HARNESS)
        g = lua.globals()
        lua.execute("OFFERS={{id='1',name='Old plot',kind='plot/x',faction='a',actor=make_id('10')}}")
        self.assertEqual(lua.eval('run(1)'), 'n=1')
        lua.execute('''OFFERS={{id='1',name='Old plot',kind='plot/x',faction='a',actor=make_id('10')},
                               {id='2',name='New plot',kind='plot/y',faction='a',actor=make_id('20')},
                               {id='3',name='A fight',kind='fight/z',faction='a',actor=make_id('30')},
                               {id='4',name='Terraform',kind='think/w',faction='a',actor=make_id('40')},
                               {id='5',name='Talk plot',kind='plot/t',faction='a'}}''')
        self.assertEqual(lua.eval('run(2)'), 'taken=3 plot/y:New_plot think/w:Terraform talk:plot/t:Talk_plot')
        self.assertEqual(list(g.calls.values()), ['signal:20:accept:2', 'signal:40:accept:4'])
        self.assertEqual(lua.eval('run(3)'), 'none')                 # each offer once


if __name__ == '__main__':
    unittest.main()
