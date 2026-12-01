"""Rule research (tools/dev/native_gate_bot_research.lua, its cheat tools/dev/native_gate_bot_research.xml). Mocked:
tests/mission_bot_harness.py, with a headquarters (800), two research modules (61, 62) and the inventory family's
script scope (the research menu's Start as one captured event)."""
import unittest
import xml.etree.ElementTree as ElementTree
from pathlib import Path

from mission_bot_harness import bot, calls


ROOT = Path(__file__).resolve().parents[1]

# The research world: W.objtype is the active objective's type; RW the research wares of the ware database, KNOWN the
# researchables listed, DONE the researched ones, MODS the research modules' production data, HAVE the HQ's wares.
RESEARCH_WORLD = r'''
      C.GetActiveObjectiveType=function() return W.objtype end
      RW={'research_a','research_b','research_c','research_mission'}
      KNOWN={research_a=true,research_b=true,research_c=true,research_mission=true}
      DONE={}
      HAVE={}
      MODS={['61']={state='empty'},['62']={state='empty'}}
      HACKED={}
      WARES={
        research_a={name='Alpha Drive',resources={{ware='energycells',amount=450},{ware='advancedcomposites',amount=88}},researchprecursors={}},
        research_b={name='Beta Shield',resources={{ware='energycells',amount=10}},researchprecursors={}},
        research_c={name='Gamma Drive',resources={{ware='energycells',amount=5}},researchprecursors={'research_a','research_mission'}},
        research_mission={name='Mission Only',resources={},researchprecursors={},ismissiononly=true},
      }
      C.GetNumWares=function(tags,research,owner,exclusion) return #RW end
      C.GetWares=function(buffer,count,tags,research,owner,exclusion)
        for i,ware in ipairs(RW) do buffer[i-1]=ware end
        return #RW
      end
      env.IsKnownItem=function(library,item) return library=='researchables' and KNOWN[item]==true end
      C.HasResearched=function(ware) return DONE[ware]==true end
      C.GetAmountOfWareAvailable=function(ware,module) return HAVE[ware] or 0 end
      C.GetNumHQs=function(faction) note('hqs:'..faction);return W.hqs end
      C.GetHQs=function(buffer,count,faction) buffer[0]=800ULL;return 1 end
      C.GetNumResearchModules=function(hq) return W.modules end
      C.GetResearchModules=function(buffer,count,hq)
        for i=0,count-1 do buffer[i]=61ULL+i end
        return count
      end
      env.GetProductionModuleData=function(module) return MODS[ids[module]] end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        if a=='ishacked' then return HACKED[ids[id]]==true end
        return base_data(id,a,b)
      end
      local base_ware=env.GetWareData
      env.GetWareData=function(ware,key)
        local entry=WARES[ware]
        if entry and key~='transport' then return entry[key] end
        return base_ware(ware,key)
      end
      C.StartResearch=function(ware,module) note('start:'..ware..':'..tostring(module)..':scope='..tostring(SCOPE)) end
      env.AddUITriggeredEvent=function(screen,control,v)
        note('ui:'..control..':'..tostring(v and ids[v.hq])..':'..tostring(v and v.research))
      end
      INV={captured=0,refused=0,refuse=false}
      INV.own_faction=function() return W.faction end
      INV.own_view=function(fn)
        note('view')
        local found,why=fn()
        return found,why
      end
      INV.script_scope=function(kind,fn)
        note('scope:'..kind)
        SCOPE=true
        fn()
        SCOPE=false
        if INV.refuse then INV.refused=INV.refused+1 else INV.captured=INV.captured+1 end
      end
      tools.session={inventory=INV}
'''

DEFAULTS = dict(objtype='research', hqs=1, modules=2, faction='player', target=0, subtype='plot', maintype='plot',
                text='Alpha Drive', cur=0, max=0)


def research_bot(extra='', **world):
    values = dict(DEFAULTS)
    values.update(world)
    return bot(RESEARCH_WORLD + extra, **values)


class ResearchWhenTests(unittest.TestCase):
    """When the rule answers, and the cases it leaves to the others."""

    def test_a_research_objective_is_taken_before_the_guidance_flight(self):
        lua, g = research_bot()
        row = lua.eval('reading(10)')
        self.assertIn('action=research_', row)
        self.assertEqual(calls(g, 'toggle'), [])                   # no guidance autopilot (rule place)

    def test_a_research_objective_at_the_headquarters_is_not_flown_to(self):
        lua, g = research_bot(target=800, text='Research anything')
        lua.execute("W.class='station'")
        row = lua.eval('reading(10)')
        self.assertIn('action=research_', row)
        self.assertEqual(calls(g, 'autopilot'), [])                # no approach

    def test_another_objective_type_is_left_to_the_other_rules(self):
        lua, g = research_bot(objtype='flyto', text='Alpha Drive')
        row = lua.eval('reading(10)')
        self.assertNotIn('action=research', row)
        self.assertIn('action=guidance_autopilot', row)

    def test_without_an_objective_type_a_text_that_names_a_research_is_taken(self):
        lua, g = research_bot(objtype=None, text='Alpha Drive')
        self.assertIn('action=research_', lua.eval('reading(10)'))

    def test_without_an_objective_type_another_text_is_not_taken(self):
        lua, g = research_bot(objtype=None, text='Fly to the gate')
        row = lua.eval('reading(10)')
        self.assertNotIn('action=research', row)
        self.assertEqual(calls(g, 'start'), [])

    def test_without_an_objective_type_and_without_a_headquarters_nothing_is_taken(self):
        lua, g = research_bot(objtype=None, text='Alpha Drive', hqs=0)
        self.assertNotIn('action=research', lua.eval('reading(10)'))


class ResearchActTests(unittest.TestCase):
    """What the rule does: the named research, its resources, the captured start, the feedback."""

    def test_the_wares_first_then_the_start_inside_the_inventory_scope(self):
        lua, g = research_bot()
        row = lua.eval('reading(10)')
        self.assertIn('action=research_supply_research_a_give=1_short=energycells:0/450,advancedcomposites:0/88', row)
        self.assertEqual(calls(g, 'ui:'), ['ui:BotResearchWares:800:research_a'])
        self.assertEqual(calls(g, 'start'), [])
        lua.execute("HAVE={energycells=450,advancedcomposites=88}")
        row = lua.eval('reading(20)')
        self.assertIn('action=research_start_research_a_module=61_try=1_captured', row)
        self.assertEqual(calls(g, 'scope'), ['scope:research'])
        self.assertEqual(calls(g, 'start'), ['start:research_a:61ULL:scope=true'])   # never outside the scope

    def test_the_named_research_by_the_encyclopedia_reference(self):
        lua, g = research_bot(text='Something else')
        lua.execute("W.refs={[1]={'Research','research_b'}};HAVE={energycells=10}")
        row = lua.eval('reading(10)')
        self.assertIn('action=research_start_research_b_module=61_try=1_captured', row)

    def test_any_research_takes_the_available_one_with_the_fewest_resources(self):
        lua, g = research_bot(text='Research anything')
        lua.execute("HAVE={energycells=100}")
        row = lua.eval('reading(10)')
        self.assertIn('action=research_start_research_b', row)     # c is locked, the mission-only one is not offered

    def test_a_locked_research_starts_its_missing_precursor_first(self):
        lua, g = research_bot(text='Gamma Drive')
        lua.execute("HAVE={energycells=450,advancedcomposites=88}")
        row = lua.eval('reading(10)')
        self.assertIn('action=research_start_research_a_for=research_c', row)   # the mission-only precursor is none

    def test_under_way_it_reports_and_while_it_waits_the_wares_cheat_again(self):
        lua, g = research_bot()
        lua.execute("HAVE={energycells=450,advancedcomposites=88}")
        lua.eval('reading(10)')
        lua.execute("MODS['61']={state='waitingforresources',blueprintware='research_a'};HAVE={energycells=450}")
        self.assertIn('action=research_waiting_research_a_give=1_short=advancedcomposites:0/88', lua.eval('reading(20)'))
        self.assertIn('action=research_waiting_research_a_short=advancedcomposites:0/88', lua.eval('reading(30)'))
        lua.eval('reading(40)')                                     # the same answer: no row
        self.assertIn('give=2', lua.eval('reading(50)'))            # still short after three readings: the cheat again
        self.assertEqual(len(calls(g, 'ui:BotResearchWares')), 2)
        lua.execute("MODS['61']={state='producing',blueprintware='research_a',cycleprogress=42.7}")
        self.assertIn('action=research_producing_research_a_progress=42', lua.eval('reading(60)'))
        lua.execute("DONE['research_a']=true;MODS['61']={state='empty'}")
        self.assertIn('action=research_done_research_a', lua.eval('reading(70)'))
        self.assertEqual(len(calls(g, 'start')), 1)

    def test_a_start_that_does_not_take_is_tried_again_at_the_next_module_then_given_up(self):
        lua, g = research_bot()
        lua.execute("HAVE={energycells=450,advancedcomposites=88}")
        rows = [lua.eval('reading(%d)' % t) for t in range(10, 130, 10)]
        self.assertEqual(calls(g, 'start'), ['start:research_a:61ULL:scope=true', 'start:research_a:62ULL:scope=true',
                                             'start:research_a:61ULL:scope=true'])
        self.assertIn('action=research_started_wait_research_a_try=1', rows[1])
        self.assertIn('action=research_gave_up_research_a_tries=3', rows[9])

    def test_a_refused_click_says_so(self):
        lua, g = research_bot()
        lua.execute("HAVE={energycells=450,advancedcomposites=88};INV.refuse=true")
        self.assertIn('action=research_start_research_a_module=61_try=1_refused', lua.eval('reading(10)'))

    def test_without_the_inventory_family_nothing_is_called(self):
        lua, g = research_bot()
        lua.execute("HAVE={energycells=450,advancedcomposites=88};tools.session=nil")
        self.assertIn('action=research_no_inventory_family_research_a', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'start'), [])

    def test_no_headquarters_yet_is_a_wait(self):
        lua, g = research_bot(hqs=0)
        self.assertIn('action=research_no_headquarters', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'start') + calls(g, 'ui:'), [])

    def test_busy_hacked_and_unlisted_modules_and_wares_start_nothing(self):
        lua, g = research_bot()
        lua.execute("HAVE={energycells=450,advancedcomposites=88};MODS['61']={state='producing',blueprintware='research_b'};HACKED['62']=true")
        self.assertIn('action=research_busy_research_a_modules=research_b,empty', lua.eval('reading(10)'))
        lua, g = research_bot()
        lua.execute("KNOWN['research_a']=false")                  # the named one's precursor is not listed yet
        lua.execute("W.text='Gamma Drive'")
        self.assertIn('action=research_not_listed_research_a_for=research_c', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'start'), [])

    def test_the_own_faction_is_asked_for_its_headquarters(self):
        lua, g = research_bot(faction='x4lan_player2')
        lua.eval('reading(10)')
        self.assertEqual(set(calls(g, 'hqs')), {'hqs:x4lan_player2'})
        self.assertIn('view', calls(g, 'view'))                     # asked inside the client's faction view

    def test_the_cheat_and_the_rule_ship_with_the_overlays(self):
        import importlib.util
        spec = importlib.util.spec_from_file_location('defaults_research', ROOT / 'tools/dev/native_gate_defaults.py')
        defaults = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(defaults)
        self.assertIn('ui/native_gate_bot_research.lua', defaults.BOT_FILES)
        self.assertIn('md/native_gate_bot_research.xml', defaults.BOT_MD_FILES)


class ResearchCheatTests(unittest.TestCase):
    """The MD cue the rule raises: its screen and control, and what it reads."""

    def test_the_cue_listens_to_the_bots_control(self):
        root = ElementTree.parse(ROOT / 'tools/dev/native_gate_bot_research.xml').getroot()
        cue = root.find("./cues/cue[@name='BotResearchWares']")
        event = cue.find('./conditions/event_ui_triggered')
        self.assertEqual(event.get('screen'), "'X4LAN_UiReplay'")
        self.assertEqual(event.get('control'), "'BotResearchWares'")
        text = ElementTree.tostring(cue, encoding='unicode')
        self.assertIn('event.param3.$hq', text)
        self.assertIn('event.param3.$research', text)
        self.assertIn('research.resources.table', text)


if __name__ == '__main__':
    unittest.main()
