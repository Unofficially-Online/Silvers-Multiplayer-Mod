"""Plot steps of the mission bot: the shared reader and fly-through (tools/dev/native_gate_bot_plot.lua) and the
per-plot rules (tools/dev/native_gate_bot_plot_<name>.lua). Mocked: tests/mission_bot_harness.py (the order of the
calls and the rows, not the game)."""
import unittest

from mission_bot_harness import bot, calls


RING = 'triggerobject_race_checkpoint_01_macro'
FINISH = 'triggerobject_race_finish_01_macro'
WORMHOLE = 'wormhole_v1_macro'
STOP_KEY = 'key:123:0'          # the stop action 0x7b
ACCELERATE = 'key:13:1'

# The game's texts the plot rules compare with, the mission's name, the active objective (type, action text), the
# target's macro and anomaly class, and where the target is in the ship's frame (W.ox right, W.oy up, W.oz ahead).
PLOT_WORLD = r'''
      TEXTS={['30222:1701']='The Gambler',['30222:1786']='Traverse',['30201:1008']='Fly into',
        ['30251:7137']='Teleport to',['30251:9134']='Wait for the next Tide',['30251:9135']='Prepare for the Tide',
        ['30251:9136']='Fly through'}
      env.ReadText=function(page,id) return TEXTS[page..':'..id] or ('ReadText'..page..'-'..id) end
      missions.missions_now=function() return {{id='900',name=W.name or 'Test mission'}} end
      C.GetActiveObjectiveType=function() return W.objtype end
      C.GetMissionIDDetails=function(m) return {activeBriefingStep=1,numBriefingObjectives=1} end
      C.GetMissionObjectiveStep3=function(m,i) return {actiontext=W.action} end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        if a=='macro' then
          if ids[id]==tostring(W.target) then return W.macro end
          return 'ship_gen_s_fighter_01_a_macro'
        end
        return base_data(id,a,b)
      end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        if c=='anomaly' then return tonumber(id)==W.target and W.anomaly==true end
        return base_class(id,c)
      end
      C.GetPositionalOffset=function(a,b) return {x=W.ox or 0,y=W.oy or 0,z=W.oz or 0} end
'''


def plot_bot(cls='object', **world):
    """The bot in PLOT_WORLD; cls is the target's class (W.class: a Python keyword)."""
    world.setdefault('maintype', 'plot')
    world.setdefault('subtype', 'plot')
    lua, g = bot(PLOT_WORLD, **world)
    g.W['class'] = cls
    return lua, g


def readings(lua, *ticks):
    return [lua.eval('reading(%d)' % t) for t in ticks]


class PlotRuleShapeTests(unittest.TestCase):
    """The plot rules' when() only reads, and holds for none of a bare reading's shapes (no env, state or mission)."""

    def test_bare_contexts_reach_the_built_in_rules(self):
        lua, g = bot()
        choose = "(function(ctx) local rule=X4LAN_MISSION_BOT.choose(ctx);return rule and rule.name or 'none' end)"
        self.assertEqual(lua.eval(choose + "({kind='none'})"), 'none')
        # a wait at a place is the hold rule's (native_gate_bot_hold.lua, 98, before place 100) since the behaviours
        # were merged; the plot rules, the point here, still hold for none of these shapes
        self.assertEqual(lua.eval(choose + "({kind='place',has_ship=true,objective_type='wait',words={},"
                                           "any=X4LAN_MISSION_BOT.any})"), 'hold')
        self.assertEqual(lua.eval(choose + "({kind='object',state={},near=true,words={},class='gate',fight=false,"
                                           "wares={},objective_type='custom'})"), 'near')

    def test_the_plot_rules_sit_between_the_built_ins_they_come_before(self):
        lua, g = bot()
        names = lua.eval("(function() local out={} for _,r in ipairs(X4LAN_MISSION_BOT.ordered()) do "
                         "out[#out+1]=r.name..'='..r.order end return table.concat(out,' ') end)()").split()
        orders = dict(n.split('=') for n in names)
        for name in ('plot_race_start', 'plot_terraforming_project'):
            self.assertTrue(int(orders['hunt']) < int(orders[name]) < int(orders['place']), name)
        for name in ('plot_race_ring', 'plot_welfare_anomaly', 'plot_mentor_anomaly', 'plot_thefan_finish',
                     'plot_thefan_tide'):
            self.assertTrue(int(orders['undock']) < int(orders[name]) < int(orders['approach']), name)


class PlotReaderTests(unittest.TestCase):
    """Reader plot: what the objective's target is for a plot, in ctx and in the row."""

    def test_a_ring_a_finish_line_and_an_anomaly_are_named_in_the_row(self):
        for macro, anomaly, word in ((RING, False, 'plotobj=ring'), (FINISH, False, 'plotobj=finish'),
                                     (WORMHOLE, False, 'plotobj=anomaly'), ('anomaly_macro', True, 'plotobj=anomaly')):
            lua, g = plot_bot(macro=macro, anomaly=anomaly, dist=9000.0)
            self.assertIn(word, lua.eval('reading(10)'))

    def test_another_target_adds_nothing(self):
        lua, g = plot_bot(cls='ship', macro='ship_gen_s_fighter_01_a_macro', dist=9000.0)
        row = lua.eval('reading(10)')
        self.assertNotIn('plotobj=', row)
        self.assertNotIn('reader_error', row)


class RaceStartTests(unittest.TestCase):
    """Rule plot_race_start: the time trial's hold, look-at and countdown objectives (a sector target)."""

    def start(self, objtype):
        return plot_bot(target=0, max=0, objtype=objtype)

    def test_the_look_at_turns_by_the_guidance_autopilot_the_hold_brakes_the_countdown_waits(self):
        lua, g = self.start('lookat')
        self.assertIn('action=race_look_turn=1_way=1', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])        # Shift+A: the guidance is the first ring
        g.W.objtype = 'hold_position'
        self.assertIn('action=race_hold_brake', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'autopilot_stop'), ['autopilot_stop'])
        self.assertEqual(calls(g, 'key:123'), [STOP_KEY])
        g.W.objtype = 'wait'
        self.assertIn('action=race_countdown', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])        # no guidance flight in the countdown

    def test_a_look_at_that_stays_is_braked_after_its_burst_and_turned_again(self):
        lua, g = self.start('lookat')
        rows = readings(lua, 10, 20, 30)
        self.assertIn('action=race_look_turn=1_way=1', rows[0])
        self.assertIn('action=race_look_brake_way=1', rows[1])
        self.assertIn('action=race_look_turn=2_way=1', rows[2])
        self.assertEqual(calls(g, 'key:123'), [STOP_KEY])

    def test_turns_without_a_countdown_switch_to_the_longer_burst(self):
        lua, g = self.start('lookat')
        rows = readings(lua, 10, 20, 30, 40, 50, 60, 70, 80, 90)
        self.assertIn('action=race_look_turn=3_way=1', rows[4])
        self.assertIn('action=race_look_turn=1_way=2', rows[6])       # three turns, no countdown: the other way
        self.assertIn('action=race_look_turning_way=2', rows[7])
        self.assertIn('action=race_look_brake_way=2', rows[8])

    def test_the_hold_presses_the_stop_key_again_while_the_ship_still_moves(self):
        lua, g = self.start('hold_position')
        rows = readings(lua, 10, 20, 30, 40)
        self.assertIn('action=race_hold_brake', rows[0])
        self.assertIn('action=race_hold_braking', rows[1])
        self.assertIn('action=race_hold_brake', rows[3])
        self.assertEqual(calls(g, 'key:123'), [STOP_KEY, STOP_KEY])

    def test_a_wait_without_the_race_start_is_left_to_the_hold(self):
        # was left to the guidance flight: a wait objective that is no race countdown is the hold rule's
        # (native_gate_bot_hold.lua, 98, after this rule at 95), which stays where the ship is and asks no guidance
        lua, g = self.start('wait')
        self.assertIn('action=hold_wait_stay_no_timer', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'toggle'), [])

    def test_a_ring_ends_the_start_so_a_later_wait_is_no_countdown(self):
        lua, g = self.start('lookat')
        lua.eval('reading(10)')
        g.W.target = 777
        g.W.macro = RING
        g.W.dist = 9000.0
        g.W.objtype = 'flyto'
        self.assertIn('action=race_ring_approach', lua.eval('reading(20)'))
        g.W.target = 0
        g.W.objtype = 'wait'
        self.assertNotIn('race_countdown', lua.eval('reading(30)'))


class RaceRingTests(unittest.TestCase):
    """Rule plot_race_ring and the fly-through (M.plot_fly_through)."""

    def test_far_from_a_ring_the_autopilot_flies_to_it_once(self):
        lua, g = plot_bot(macro=RING, dist=9000.0, objtype='flyto')
        self.assertIn('action=race_ring_approach', lua.eval('reading(10)'))
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:777'])

    def test_a_ring_in_another_sector_is_reached_by_the_autopilot(self):
        lua, g = plot_bot(macro=RING, sector='s2', dist=10.0, objtype='flyto')
        self.assertIn('action=race_ring_route', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:777'])

    def test_near_a_ring_on_the_nose_line_the_autopilot_ends_and_the_throttle_pushes_through(self):
        lua, g = plot_bot(macro=RING, dist=2000.0, oz=2000.0, objtype='flyto')
        lua.execute('AP=true')
        self.assertIn('action=race_ring_way=keys_push_taps=1', lua.eval('reading(10)'))
        self.assertIn('autopilot_stop', calls(g))
        self.assertEqual(calls(g, 'key:13'), [ACCELERATE])

    def test_the_pushes_stop_at_the_tap_limit(self):
        lua, g = plot_bot(macro=RING, dist=2000.0, oz=2000.0, objtype='flyto')
        rows = readings(lua, 10, 20, 30, 40, 50, 60, 70)
        self.assertIn('action=race_ring_way=keys_push_taps=6', rows[5])
        self.assertIn('action=race_ring_way=keys_coast_taps=6', rows[6])
        self.assertEqual(calls(g, 'key:13:1'), [ACCELERATE] * 6)

    def test_a_ring_beside_the_nose_line_is_lined_up_by_strafing(self):
        lua, g = plot_bot(macro=RING, dist=1500.0, ox=150.0, oz=1500.0, objtype='flyto')
        self.assertIn('action=race_ring_way=keys_line_up_key=7_beside=150', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'key:7'), ['key:7:1'])
        lua, g = plot_bot(macro=RING, dist=1500.0, oy=-100.0, oz=1500.0, objtype='flyto')
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'key:9'), ['key:9:1'])              # below the line: strafe down

    def test_a_ring_behind_the_ship_is_turned_to_by_the_autopilot_once_far_enough(self):
        lua, g = plot_bot(macro=RING, dist=2000.0, oz=-500.0, objtype='flyto')
        self.assertIn('action=race_ring_way=keys_turn_misses=0', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:777'])
        lua, g = plot_bot(macro=RING, dist=800.0, oz=-500.0, objtype='flyto')
        self.assertIn('action=race_ring_way=keys_clear_push_taps=1', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot:'), [])                  # too near to turn: fly on, clear of it

    def test_a_turn_under_way_goes_on_inside_the_turn_radius_until_the_ring_is_on_the_line(self):
        lua, g = plot_bot(macro=RING, dist=2000.0, ox=900.0, oz=200.0, objtype='flyto')
        self.assertIn('action=race_ring_way=keys_turn', lua.eval('reading(10)'))
        g.W.dist = 1200.0                                           # nearer, the autopilot still turning
        self.assertIn('action=race_ring_way=keys_turning', lua.eval('reading(20)'))
        self.assertNotIn('autopilot_stop', calls(g))
        g.W.ox = 10.0                                               # on the line now: the keys take it through
        g.W.oz = 1200.0
        self.assertIn('action=race_ring_way=keys_push_taps=1', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777', 'autopilot_stop'])

    def test_passes_beside_the_ring_bring_the_autopilot_way_and_a_stalled_autopilot_the_keys_again(self):
        lua, g = plot_bot(macro=RING, dist=1000.0, objtype='flyto')
        rows = []
        for t in range(10, 70, 10):
            g.W.oz = 500.0 if (t // 10) % 2 == 1 else -300.0      # ahead, behind, ahead, behind ...
            rows.append(lua.eval('reading(%d)' % t))
        self.assertIn('action=race_ring_way=keys_clear_push', rows[1])
        self.assertIn('action=race_ring_way=keys_missed_next_way=autopilot', rows[5])
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:777'])
        for t in (70, 80, 90):
            lua.execute('AP=false')                                 # the autopilot ended near the ring
            row = lua.eval('reading(%d)' % t)
        self.assertIn('action=race_ring_way=keys', lua.eval('reading(100)'))
        self.assertIn('stalled_next_way=keys', row)

    def test_another_object_is_left_to_the_generic_rules(self):
        lua, g = plot_bot(macro='station_gen_factory_base_01_macro', dist=1000.0, objtype='flyto')
        self.assertIn('action=near', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'key:'), [])


class WelfareAnomalyTests(unittest.TestCase):
    """Rule plot_welfare_anomaly: the welfare plot's anomaly mission flies into its wormholes."""

    def test_find_drek_flies_into_the_anomaly(self):
        lua, g = plot_bot(name='The Gambler', macro=WORMHOLE, dist=2000.0, oz=2000.0, objtype='find')
        row = lua.eval('reading(10)')
        self.assertIn('action=anomaly_find_drek_way=keys_push_taps=1', row)
        self.assertIn('plotobj=anomaly', row)

    def test_the_traversals_fly_through_the_anomaly_of_the_sector(self):
        lua, g = plot_bot(name='The Gambler', macro=WORMHOLE, dist=9000.0, objtype='custom', action='Traverse')
        self.assertIn('action=anomaly_traverse_approach', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:777'])
        g.W.target = 778                                            # through: the other anomaly is the target
        g.W.dist = 100.0
        g.W.oz = -50.0
        lua.execute("C.IsComponentClass=function(id,c) return c=='object' end")
        row = lua.eval('reading(20)')
        self.assertIn('action=anomaly_traverse_way=keys_clear_push_taps=1', row)

    def test_an_anomaly_of_another_mission_is_left_to_the_generic_approach(self):
        lua, g = plot_bot(name='Some other mission', macro=WORMHOLE, dist=9000.0, objtype='find')
        self.assertIn('action=autopilot', lua.eval('reading(10)'))
        lua, g = plot_bot(name='Some other mission', macro=WORMHOLE, dist=1000.0, oz=1000.0, objtype='find')
        self.assertIn('action=near', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'key:'), [])


class MentorAnomalyTests(unittest.TestCase):
    """Rule plot_mentor_anomaly: the HQ plot's "Fly into: Anomaly"."""

    def test_fly_into_the_anomaly(self):
        lua, g = plot_bot(macro=WORMHOLE, dist=2000.0, oz=2000.0, objtype='custom', action='Fly into')
        self.assertIn('action=anomaly_fly_into_way=keys_push_taps=1', lua.eval('reading(10)'))

    def test_another_action_on_an_anomaly_is_not_taken(self):
        lua, g = plot_bot(macro=WORMHOLE, dist=1000.0, objtype='custom', action='Scan')
        self.assertIn('action=near', lua.eval('reading(10)'))


class TheFanTests(unittest.TestCase):
    """Rules plot_thefan_finish (Ch7) and plot_thefan_tide (Ch9)."""

    def test_the_finish_line_is_flown_through_and_kept_when_the_teleport_is_asked(self):
        lua, g = plot_bot(macro=FINISH, dist=9000.0, objtype='custom', action='Race towards the finish line')
        self.assertIn('action=race_finish_approach', lua.eval('reading(10)'))
        g.W.target = 778                                            # Teleport to: the second ship
        g.W.macro = 'ship_gen_m_fighter_01_a_macro'
        g.W.action = 'Teleport to'
        lua.execute('AP=false')
        row = lua.eval('reading(20)')
        self.assertIn('action=race_finish_no_teleport_approach', row)
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:777', 'autopilot:777'])   # the finish line, not the ship

    def test_a_teleport_without_a_finish_line_seen_is_not_taken(self):
        lua, g = plot_bot(cls='ship', target=778, macro='ship_gen_m_fighter_01_a_macro', dist=9000.0, objtype='custom',
                          action='Teleport to')
        self.assertIn('action=autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:778'])

    def test_a_closed_tide_anomaly_is_waited_at_from_a_distance(self):
        lua, g = plot_bot(macro=WORMHOLE, dist=20000.0, objtype='custom', action='Wait for the next Tide')
        self.assertIn('action=tide_wait_approach', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:777'])
        g.W.dist = 4000.0
        self.assertIn('action=tide_wait_brake', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'autopilot_stop') + calls(g, 'key:123'), ['autopilot_stop', STOP_KEY])
        g.W.action = 'Prepare for the Tide'
        self.assertIn('action=tide_prepare_holding', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'key:'), [STOP_KEY])                # no key, no flight while it is closed

    def test_an_open_tide_anomaly_is_flown_through(self):
        lua, g = plot_bot(macro=WORMHOLE, dist=2000.0, oz=2000.0, objtype='custom', action='Fly through')
        self.assertIn('action=tide_open_way=keys_push_taps=1', lua.eval('reading(10)'))


# The headquarters (4100) in the world's cluster (4200), whose terraforming mission is W.world (default the bot's
# mission 900), its projects and what each improves; the inventory family's scope as the script ops have it.
TERRAFORM_WORLD = PLOT_WORLD + r'''
      tools.session={inventory={script_scope=function(kind,fn) note('scope:'..kind);fn() end}}
      C.GetNumHQs=function(faction) return W.hqs or 1 end
      C.GetHQs=function(buffer,count,faction) buffer[0]=4100;return 1 end
      C.GetContextByClass=function(id,class,includeself) return 4200ULL end
      C.GetTerraformingMissionInfo=function(cluster) return {missionid=(W.world or 900)+0ULL,missioncompleted=false} end
      C.GetTerraformingActiveProject=function(cluster) return W.active or '' end
      PROJECTS={
        {id='pwr_antimatter',name='Antimatter Power',effects={{stat='power',good=true}}},
        {id='ter_radioactive_cleanup',name='Radioactive Cleanup',
          effects={{stat='power',good=false},{stat='radioactivity',good=true}}},
        {id='res_bubblecity',name='Bubble City',effects={{stat='population',good=true}}},
        {id='res_arcology',name='Arcology',effects={{stat='population',good=true}}}}
      C.GetNumTerraformingProjects=function(cluster,events) return #PROJECTS end
      C.GetTerraformingProjects2=function(buffer,count,cluster,events)
        for i,project in ipairs(PROJECTS) do
          buffer[i-1].id=project.id
          buffer[i-1].name=project.name
          buffer[i-1].numprimaryeffects=#project.effects
          buffer[i-1].numsideeffects=0
        end
        return #PROJECTS
      end
      C.GetTerraformingProjectEffects=function(buffer,count,cluster,id)
        for _,project in ipairs(PROJECTS) do
          if project.id==id then
            for j,effect in ipairs(project.effects) do
              buffer[j-1].stat=effect.stat
              buffer[j-1].isbeneficial=effect.good
              buffer[j-1].issideeffect=false
            end
            return #project.effects
          end
        end
        return 0
      end
      STATS={radioactivity='Radioactivity',population='Population',power='Power'}
      C.GetTerraformingStat=function(stat) return {name=STATS[stat]} end
      BLOCKED={}
      C.CanStartTerraformingProject=function(cluster,id) return not BLOCKED[id] end
      C.StartTerraformingProject=function(cluster,id) note('terraform:'..tostring(cluster)..':'..id) end
'''


def terraform_bot(**world):
    world.setdefault('maintype', 'think')
    world.setdefault('subtype', 'think')
    world.setdefault('target', 0)
    world.setdefault('max', 0)
    lua, g = bot(TERRAFORM_WORLD, **world)
    return lua, g


class TerraformingTests(unittest.TestCase):
    """Rule plot_terraforming_project: the project the world's objective asks for, started in the inventory family's
    scope (as the Terraforming menu's Start button)."""

    def test_build_project_starts_the_project_the_objective_names(self):
        lua, g = terraform_bot(objtype='build_project', text='Build project: Bubble City')
        self.assertIn('action=terraform_start_res_bubblecity_named', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'scope') + calls(g, 'terraform'),
                         ['scope:terraform', 'terraform:4200ULL:res_bubblecity'])
        self.assertEqual(calls(g, 'toggle'), [])                    # no guidance flight for a menu objective

    def test_neutralize_starts_a_project_that_improves_the_named_stat(self):
        lua, g = terraform_bot(objtype='neutralize', text='Radioactivity')
        self.assertIn('action=terraform_start_ter_radioactive_cleanup_improves=radioactivity', lua.eval('reading(10)'))

    def test_build_housing_starts_a_project_for_the_population(self):
        lua, g = terraform_bot(objtype='build_housing', text='Housing for 1,000,000 people')
        self.assertIn('action=terraform_start_res_bubblecity_improves=population', lua.eval('reading(10)'))

    def test_a_running_project_is_waited_for(self):
        lua, g = terraform_bot(objtype='build_project', text='Build project: Bubble City', active='pwr_antimatter')
        self.assertIn('action=terraform_running_pwr_antimatter', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'terraform'), [])

    def test_a_start_that_brings_no_active_project_is_followed_by_the_next(self):
        lua, g = terraform_bot(objtype='build_housing', text='Housing for 1,000,000 people')
        rows = readings(lua, 10, 20, 30, 40)
        self.assertIn('action=terraform_start_res_bubblecity', rows[0])
        self.assertIn('action=terraform_starting_res_bubblecity', rows[1])
        self.assertIn('action=terraform_start_res_arcology_improves=population', rows[3])
        self.assertEqual(calls(g, 'terraform'), ['terraform:4200ULL:res_bubblecity', 'terraform:4200ULL:res_arcology'])

    def test_a_named_project_that_cannot_start_is_not_started(self):
        lua, g = terraform_bot(objtype='build_project', text='Build project: Antimatter Power')
        lua.execute("BLOCKED={pwr_antimatter=true}")
        self.assertIn('action=terraform_none_startable', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'terraform'), [])

    def test_without_the_inventory_family_or_at_another_world_nothing_is_started(self):
        lua, g = terraform_bot(objtype='build_project', text='Build project: Bubble City')
        lua.execute('tools.session=nil')
        self.assertIn('action=terraform_needs_inventory_family', lua.eval('reading(10)'))
        lua, g = terraform_bot(objtype='build_project', text='Build project: Bubble City', world=901)
        self.assertIn('action=terraform_hq_elsewhere', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'terraform') + calls(g, 'scope'), [])

    def test_a_start_the_scope_refuses_is_named_in_the_row(self):
        lua, g = terraform_bot(objtype='build_project', text='Build project: Bubble City')
        lua.execute("tools.session.inventory.script_scope=function(kind,fn) error('refused') end")
        self.assertIn('action=terraform_start_failed_res_bubblecity', lua.eval('reading(10)'))

    def test_other_missions_and_objectives_are_not_taken(self):
        lua, g = terraform_bot(maintype='generic', subtype='deliver', objtype='build_project', text='Bubble City')
        self.assertNotIn('terraform', lua.eval('reading(10)'))
        lua, g = terraform_bot(objtype='relocate', text='Move the HQ')
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))


if __name__ == '__main__':
    unittest.main()
