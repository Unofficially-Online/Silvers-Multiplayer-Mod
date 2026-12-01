"""Reader collect and rules collect, collect_lockbox, collect_loot (tools/dev/native_gate_bot_collect.lua). Mocked:
tests/mission_bot_harness.py (the order of the calls and the rows, not the game)."""
import unittest

from mission_bot_harness import base, bot, calls


# Pickup objects by their digits: DROPS[d] = {class, dist, sector, locks, hull, enemy, lock_ids}. TARGETS (when set)
# are the objective's targets in order; LOOSE the ownerless objects of the player's sector; ENEMIES the Xenon ships of
# the player's sector (for the hunt); GONE the objects that left the world. A lockbox's lock_ids are the locks rule
# subtarget_lockbox (native_gate_bot_subtarget.lua) reads with GetComponentData(box, 'locks'), its hull the one it reads
# with 'hullpercent'.
COLLECT_WORLD = r'''
      DROPS={}
      TARGETS=nil
      LOOSE={}
      ENEMIES={}
      GONE={}
      local function drop_of(id)
        return DROPS[tostring(tonumber(id))]
      end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        local drop=drop_of(id)
        if drop then
          return c==drop.class
        end
        return base_class(id,c)
      end
      local base_distance=C.GetDistanceBetween
      C.GetDistanceBetween=function(a,b)
        local drop=drop_of(b)
        if drop then
          return drop.dist
        end
        return base_distance(a,b)
      end
      local base_target=C.GetMissionIDObjectiveTarget
      C.GetMissionIDObjectiveTarget=function(m,i)
        if TARGETS then
          return (TARGETS[i] and tonumber(TARGETS[i]) or 0)+0ULL
        end
        return base_target(m,i)
      end
      local base_objective=C.GetMissionIDObjective2
      C.GetMissionIDObjective2=function(m)
        local objective=base_objective(m)
        if TARGETS then
          objective.numTargets=#TARGETS
        end
        return objective
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        local drop=DROPS[ids[id]]
        if drop and a=='sectorid' then
          return drop.sector or W.own_sector
        end
        if drop and a=='numlocks' then
          return drop.locks,drop.hull
        end
        if drop and a=='hullpercent' then
          return drop.hull
        end
        if drop and a=='locks' and drop.lock_ids then
          local locks={}
          for _,lock in ipairs(drop.lock_ids) do
            locks[#locks+1]=make_id(lock)
          end
          return locks
        end
        if drop and a=='isenemy' then
          return drop.enemy==true
        end
        return base_data(id,a,b)
      end
      env.IsValidComponent=function(id)
        return not GONE[ids[id]]
      end
      env.GetContainedObjectsByOwner=function(faction,sector)
        local out={}
        if faction=='ownerless' then
          for _,digits in ipairs(LOOSE) do
            out[#out+1]=make_id(digits)
          end
        end
        if faction=='xenon' then
          for _,digits in ipairs(ENEMIES) do
            out[#out+1]=make_id(digits)
          end
        end
        return out
      end
'''


def world(**extra):
    """The collect world: the mission's first target (777) is a drop unless the test says otherwise."""
    settings = dict(maintype='generic', subtype='find', class_='collectable', dist=9000.0, text='Collect', cur=0, max=1)
    settings.update(extra)
    if 'class_' in settings:
        settings['class'] = settings.pop('class_')
    return bot(COLLECT_WORLD, **settings)


def action(row):
    return row.split(' action=')[1].split(' ')[0]


def setting(lua, name):
    return int(lua.eval('X4LAN_MISSION_BOT.' + name))


def readings(lua, count, first=1):
    """The actions of `count` readings, ten ticks apart, from reading `first` on (a reading without a row said the same
    as the one before)."""
    actions = []
    for i in range(count):
        row = lua.eval('reading(%d)' % (10 * (first + i)))
        if row:
            actions.append(action(row))
        else:
            actions.append(actions[-1] if actions else '')
    return actions


class CollectDropTests(unittest.TestCase):
    """The objective's drop: the autopilot, the magnet near it, the throttle keys through it, set aside when it stalls."""

    def test_far_the_autopilot_flies_to_the_drop_once_and_the_guns_stay_off(self):
        lua, g = world()
        row = lua.eval('reading(10)')
        self.assertEqual(action(row), 'collect_777_autopilot_9000')
        self.assertIn('collect=777/collectable/objective', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])     # flying already: not asked again
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_near_with_the_autopilot_on_it_stays_on_and_the_magnet_is_tapped(self):
        lua, g = world()
        lua.eval('reading(10)')
        g.W.dist = 800.0
        row = lua.eval('reading(20)')
        self.assertEqual(action(row), 'collect_777_autopilot_in_800_magnet')
        self.assertEqual(calls(g, 'key'), ['key:80:1'])
        self.assertNotIn('autopilot_stop', base.values(g.calls))
        lua.eval('reading(26)')                                          # the tap is let go after M.BOT_TAP ticks
        self.assertEqual(calls(g, 'key'), ['key:80:1', 'key:80:0'])

    def test_near_without_the_autopilot_it_is_asked_once(self):
        lua, g = world(dist=800.0)
        row = lua.eval('reading(10)')
        self.assertEqual(action(row), 'collect_777_autopilot_in_800')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])

    def test_the_autopilot_stopped_short_the_throttle_keys_take_the_ship_through(self):
        lua, g = world(dist=800.0)
        lua.eval('reading(10)')                                          # the autopilot onto it
        lua.execute('AP=false')                                          # X4's autopilot stopped short
        row = lua.eval('reading(20)')
        self.assertEqual(action(row), 'collect_777_through_taps=1_800')
        self.assertEqual(calls(g, 'key'), ['key:13:1'])
        g.W.dist = 30.0                                                  # inside: it coasts on, the magnet pulls
        self.assertEqual(action(lua.eval('reading(30)')), 'collect_777_magnet_taps=1_30')
        self.assertEqual(calls(g, 'key')[-1], 'key:80:1')

    def test_passed_by_a_little_it_brakes_and_by_more_the_autopilot_turns_back(self):
        lua, g = world(dist=800.0)
        lua.eval('reading(10)')
        lua.execute('AP=false')
        lua.eval('reading(20)')                                          # through taps=1
        g.W.dist = 300.0
        lua.eval('reading(30)')                                          # through taps=2
        g.W.dist = 450.0                                                 # passed it
        self.assertEqual(action(lua.eval('reading(40)')), 'collect_777_brake_taps=1_450')
        self.assertEqual(calls(g, 'key')[-1], 'key:14:1')
        g.W.dist = 900.0                                                 # passed it by more than M.BOT_COLLECT_PASSED
        self.assertEqual(action(lua.eval('reading(50)')), 'collect_777_turn_back_taps=1_passes=1_900')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777', 'autopilot:777'])

    def test_the_only_drop_stalled_is_set_aside_and_then_taken_again_with_the_other_way(self):
        lua, g = world(dist=800.0)
        give_up = setting(lua, 'BOT_COLLECT_GIVE_UP')
        actions = readings(lua, give_up + 1)                             # the first reading near it sets the mark
        self.assertEqual(actions[-1], 'collect_777_skip_stalled=%d_passes=0_800' % give_up)
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot_stop')
        retry = readings(lua, 1, first=give_up + 2)[0]                   # the only one: taken again at once
        self.assertEqual(retry, 'collect_777_through_taps=1_800_retry=1')   # retry 1: the throttle keys first
        self.assertEqual(calls(g, 'key')[-1], 'key:13:1')

    def test_the_second_retry_starts_with_the_autopilot_again(self):
        lua, g = world(dist=800.0)
        give_up = setting(lua, 'BOT_COLLECT_GIVE_UP')
        actions = readings(lua, 2 * give_up + 3)
        self.assertIn('collect_777_autopilot_in_800_retry=2', actions)

    def test_headway_does_not_count_and_the_drop_is_not_set_aside(self):
        lua, g = world(dist=2400.0)
        for i in range(24):                                              # 100 m nearer at every reading
            g.W.dist = 2400.0 - 100.0 * i
            row = lua.eval('reading(%d)' % (10 * (i + 1)))
            self.assertNotIn('skip', action(row))

    def test_of_two_drops_the_stalled_one_is_set_aside_and_the_other_taken(self):
        lua, g = world(target=0, class_='none')
        lua.execute('''
          DROPS={['6001']={class='collectable',dist=800.0},['6002']={class='collectable',dist=2000.0}}
          TARGETS={'6001','6002'}''')
        give_up = setting(lua, 'BOT_COLLECT_GIVE_UP')
        actions = readings(lua, give_up + 2)
        self.assertEqual(actions[give_up], 'collect_6001_skip_stalled=%d_passes=0_800' % give_up)
        self.assertEqual(actions[-1], 'collect_6002_autopilot_in_2000')

    def test_a_set_aside_drop_comes_back_after_its_readings(self):
        lua, g = world(target=0, class_='none')
        lua.execute('''
          DROPS={['6001']={class='collectable',dist=800.0},['6002']={class='collectable',dist=2000.0}}
          TARGETS={'6001','6002'}''')
        give_up = setting(lua, 'BOT_COLLECT_GIVE_UP')
        retry = setting(lua, 'BOT_COLLECT_RETRY')
        readings(lua, give_up + 1)                                       # 6001 set aside
        lua.execute("DROPS['6002'].dist=99999.0;DROPS['6002'].sector='s9'")  # 6002 elsewhere now
        actions = readings(lua, retry + 1, first=give_up + 2)
        self.assertTrue(actions[0].startswith('collect_6002_autopilot'))
        self.assertTrue(actions[-1].startswith('collect_6001_'))

    def test_turn_backs_are_counted_and_set_the_drop_aside(self):
        lua, g = world(dist=800.0)
        passes = setting(lua, 'BOT_COLLECT_PASSES')
        lua.eval('reading(10)')                                          # the autopilot onto it
        tick = 20
        for i in range(passes):
            lua.execute('AP=false')                                      # it stopped short: the throttle keys
            g.W.dist = 300.0
            lua.eval('reading(%d)' % tick)
            g.W.dist = 900.0
            row = lua.eval('reading(%d)' % (tick + 10))
            self.assertRegex(action(row), r'^collect_777_turn_back_taps=\d_passes=%d_900$' % (i + 1))
            tick += 20
        lua.execute('AP=false')
        g.W.dist = 300.0
        row = lua.eval('reading(%d)' % tick)
        self.assertEqual(action(row), 'collect_777_skip_stalled=0_passes=%d_300' % passes)

    def test_progress_starts_the_count_again(self):
        lua, g = world(dist=800.0)
        give_up = setting(lua, 'BOT_COLLECT_GIVE_UP')
        readings(lua, give_up)
        g.W.cur = 1                                                      # one of them counted
        for later in readings(lua, 3, first=give_up + 1):
            self.assertNotIn('skip', later)

    def test_of_several_targets_the_nearest_in_the_sector_and_then_the_next(self):
        lua, g = world(target=0, class_='none')
        lua.execute('''
          DROPS={['6001']={class='collectable',dist=4000.0},['6002']={class='collectable',dist=1200.0},
                 ['6003']={class='collectable',dist=10.0,sector='s9'},['6004']={class='ship',dist=5.0}}
          TARGETS={'6001','6002','6003','6004'}''')
        row = lua.eval('reading(10)')
        self.assertEqual(action(row), 'collect_6002_autopilot_in_1200')
        lua.execute("TARGETS={'6001','6003'}")                          # 6002 collected: it left the group
        self.assertEqual(action(lua.eval('reading(20)')), 'collect_6001_autopilot_4000')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:6002', 'autopilot:6001'])

    def test_the_drop_gone_for_is_kept_unless_another_is_clearly_nearer(self):
        lua, g = world(target=0, class_='none')
        lua.execute('''
          DROPS={['6001']={class='collectable',dist=500.0},['6002']={class='collectable',dist=900.0}}
          TARGETS={'6001','6002'}''')
        self.assertEqual(action(lua.eval('reading(10)')), 'collect_6001_autopilot_in_500')
        lua.execute("DROPS['6001'].dist=600.0;DROPS['6002'].dist=400.0")    # a little nearer: it stays with 6001
        self.assertTrue(action(lua.eval('reading(20)')).startswith('collect_6001_'))
        lua.execute("DROPS['6002'].dist=100.0")                             # clearly nearer: it switches
        self.assertEqual(action(lua.eval('reading(30)')), 'collect_6002_autopilot_in_100')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:6001', 'autopilot:6002'])

    def test_a_drop_in_another_sector_is_reached_by_the_autopilot(self):
        lua, g = world(sector='s2')
        lua.execute("DROPS={['777']={class='collectable',dist=10.0,sector='s2'}}")
        self.assertEqual(action(lua.eval('reading(10)')), 'collect_777_autopilot_-1')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])


class CollectLockboxTests(unittest.TestCase):
    """The objective's lockbox. Rule subtarget_lockbox (native_gate_bot_subtarget.lua, the backlog's fight_subtargets)
    opens it by its locks and never fires at the box; collect's own stopgap (rule collect_lockbox: fire at the box with
    a hull guard) gave way to it when the behaviours were merged. Collect keeps its part: the box in the row (box=),
    the loot window when the box opens, the objective's drop before the box, and no collect rule firing at a box. The
    tests that pinned collect_lockbox's answers now pin the owner's in the same situation."""

    def test_far_the_approach_flies_there_and_near_the_lock_rule_takes_the_box(self):
        # was collect_lockbox's own autopilot far and close-in fire near: beyond subtarget_lockbox's take-over
        # (M.SUBTARGET_TAKEOVER) the approach rule flies there; nearer, subtarget_lockbox holds its band and shoots
        # the lock, not the box
        lua, g = world(class_='lockbox')
        lua.execute("DROPS={['777']={class='lockbox',dist=9000.0,locks=3,hull=100,lock_ids={'7101'}}}")
        row = lua.eval('reading(10)')
        self.assertEqual(action(row), 'autopilot')
        self.assertIn('box=777/3', row)
        self.assertNotIn('collect=', row)
        lua.execute("DROPS['777'].dist=500.0")
        row = lua.eval('reading(20)')
        self.assertEqual(action(row), 'subtarget_lockbox_777_lock=7101_locks=1_from=data_standoff_stop_500_fire')
        self.assertEqual(calls(g, 'target'), ['target:7101ULL'])          # the lock is the soft target, not the box
        self.assertIn('aim:2:1', base.values(g.calls))

    def test_a_low_hull_with_locks_left_stops_the_guns(self):
        # was collect_lockbox's floor of 35 %: subtarget_lockbox holds fire under its own M.SUBTARGET_BOX_HULL_FLOOR
        lua, g = world(class_='lockbox')
        lua.execute("DROPS={['777']={class='lockbox',dist=300.0,locks=2,hull=30,lock_ids={'7101','7102'}}}")
        row = lua.eval('reading(10)')
        self.assertEqual(action(row), 'subtarget_lockbox_777_hold_fire_box_hull=30')
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_a_box_that_has_to_hold_fire_is_never_fired_at(self):
        # was: collect_lockbox set such a box aside after its hold readings and went on to the next box.
        # subtarget_lockbox works on the objective's first target only and holds fire there; the hand-over to the next
        # box is an open item of docs/MISSION-BOT-RULES.md
        lua, g = world(target=0, class_='none')
        lua.execute('''
          DROPS={['777']={class='lockbox',dist=300.0,locks=2,hull=30,lock_ids={'7101','7102'}},
                 ['778']={class='lockbox',dist=1800.0,locks=3,hull=100,lock_ids={'7201'}}}
          TARGETS={'777','778'}''')
        for later in readings(lua, 6):
            self.assertEqual(later, 'subtarget_lockbox_777_hold_fire_box_hull=30')
        self.assertEqual(calls(g, 'target'), [])
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_a_box_that_reads_no_locks_but_is_still_a_target_is_not_fired_at(self):
        lua, g = world(class_='lockbox')
        lua.execute("DROPS={['777']={class='lockbox',dist=300.0,locks=0,hull=80,lock_ids={}}}")
        row = lua.eval('reading(10)')
        self.assertEqual(action(row), 'subtarget_lockbox_777_locks=0_ask_standoff_stop_300')
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_the_last_lock_is_shot_as_a_lock(self):
        # was: collect_lockbox fired at the box in bursts with one lock left, so that the drops spilling out were not
        # shot; subtarget_lockbox aims at the lock itself (a drop is never its soft target) and fires on
        lua, g = world(class_='lockbox')
        lua.execute("DROPS={['777']={class='lockbox',dist=300.0,locks=1,hull=80,lock_ids={'7101'}}}")
        self.assertIn('_lock=7101_locks=1_', action(lua.eval('reading(10)')))
        self.assertEqual(calls(g, 'aim'), ['aim:2:1'])
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'aim'), ['aim:2:1'])                    # no burst: the guns stay on the lock
        self.assertEqual(calls(g, 'target'), ['target:7101ULL'])

    def test_an_opened_lockbox_opens_the_loot_window_for_its_drops(self):
        lua, g = world(class_='lockbox', subtype='destroy', target=0)
        lua.execute('''
          DROPS={['777']={class='lockbox',dist=300.0,locks=2,hull=80,lock_ids={'7101','7102'}},
                 ['6001']={class='collectable',dist=900.0}}
          TARGETS={'777'}''')
        self.assertIn('fire', action(lua.eval('reading(10)')))           # subtarget_lockbox shoots a lock
        lua.execute("GONE['777']=true;TARGETS={};LOOSE={'6001'}")        # opened: its drops float next to the ship
        row = lua.eval('reading(20)')
        self.assertEqual(action(row), 'collect_6001_autopilot_in_900')
        self.assertIn('collect=6001/collectable/near', row)
        self.assertEqual(base.values(g.calls)[-2:], ['aim:0:0', 'autopilot:6001'])   # the guns off first

    def test_a_box_left_by_the_objective_at_no_locks_opens_the_loot_window(self):
        lua, g = world(target=0, class_='none', subtype='find')
        lua.execute('''
          DROPS={['777']={class='lockbox',dist=300.0,locks=2,hull=80},['6001']={class='collectable',dist=900.0}}
          TARGETS={'777'}''')
        lua.eval('reading(10)')
        lua.execute("DROPS['777'].locks=0;TARGETS={};LOOSE={'6001'}")    # the objective moved on, the box stays
        self.assertEqual(action(lua.eval('reading(20)')), 'collect_6001_autopilot_in_900')

    def test_a_drop_of_the_objective_goes_before_its_lockbox(self):
        lua, g = world(target=0, class_='none')
        lua.execute('''
          DROPS={['777']={class='lockbox',dist=300.0,locks=3,hull=100},['6001']={class='collectable',dist=900.0}}
          TARGETS={'777','6001'}''')
        row = lua.eval('reading(10)')
        self.assertEqual(action(row), 'collect_6001_autopilot_in_900')    # subtarget_lockbox gives way to the drop
        self.assertIn('box=777/3', row)

    def test_the_box_the_reader_names_is_left_to_the_lock_rule(self):
        # was: the stopgap could be replaced by its name. Now no collect rule answers a box, and the reader's
        # ctx.collect_box is there for any rule (a test rule asked first reads it here)
        lua, g = world(class_='lockbox')
        lua.execute('''DROPS={['777']={class='lockbox',dist=300.0,locks=3,hull=100}}
          SEEN=nil
          X4LAN_MISSION_BOT.rule{name='zz_sees_the_box',order=1,
            when=function(ctx)
              SEEN=ctx.collect_box and (ctx.collect_box.digits..'/'..tostring(ctx.collect_box.locks))
              return false
            end,
            act=function(ctx)
              return ''
            end}''')
        names = lua.eval("(function() local out={} for _,r in ipairs(X4LAN_MISSION_BOT.rules) do "
                         "out[#out+1]=r.name end return table.concat(out,' ') end)()").split()
        self.assertNotIn('collect_lockbox', names)
        self.assertTrue(action(lua.eval('reading(10)')).startswith('subtarget_lockbox_777_'))
        self.assertEqual(lua.eval('SEEN'), '777/3')
        self.assertNotIn('aim:2:1', base.values(g.calls))


class CollectLootTests(unittest.TestCase):
    """Drops near the ship after a kill: picked up before the next flight, not while an enemy is near, not unasked."""

    def kill(self, **extra):
        settings = dict(class_='ship', subtype='destroy', enemy=True, dist=800.0)
        settings.update(extra)
        lua, g = world(**settings)
        self.assertIn('fire', action(lua.eval('reading(10)')))           # the fight rule shoots 777
        lua.execute('''GONE['777']=true
          DROPS={['6001']={class='collectable',dist=700.0},['6002']={class='collectable',dist=9000.0},
                 ['6003']={class='lockbox',dist=100.0}}
          LOOSE={'6001','6002','6003'}''')
        return lua, g

    def test_after_a_kill_the_nearest_drop_near_the_ship_is_picked_up_first(self):
        lua, g = self.kill()
        g.W.target = 0                                                   # the objective's next step is a place
        row = lua.eval('reading(20)')
        self.assertEqual(action(row), 'collect_6001_autopilot_in_700')   # not the far one, not the lockbox
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:6001'])
        self.assertNotIn('toggle:false', base.values(g.calls))           # the guidance flight waits

    def test_without_a_kill_the_fight_goes_on_and_no_drop_is_looked_for(self):
        lua, g = world(class_='ship', subtype='destroy', enemy=True, dist=800.0)
        lua.eval('reading(10)')
        lua.execute("LOOSE={'6001'};DROPS={['6001']={class='collectable',dist=700.0}}")
        row = lua.eval('reading(20)')                                    # 777 is still there: no loot window
        self.assertIn('fire', action(row))
        self.assertNotIn('collect=', row)

    def test_a_second_enemy_near_keeps_the_loot_for_later(self):
        lua, g = self.kill()
        lua.execute("TARGETS={'4242'};DROPS['4242']={class='ship',dist=1000.0}")
        g.W.enemy = True
        base_data = r'''
          local data=env.GetComponentData
          env.GetComponentData=function(id,a,b)
            if ids[id]=='4242' and a=='sector' then
              return W.own_sector,true
            end
            return data(id,a,b)
          end'''
        lua.execute(base_data)
        row = lua.eval('reading(20)')
        self.assertIn('fire', action(row))                               # the fight rule: 4242 is hostile and near
        self.assertIn('collect=6001/collectable/near', row)

    def test_the_loot_window_closes_after_its_readings(self):
        lua, g = self.kill()
        g.W.target = 0
        window = setting(lua, 'BOT_COLLECT_LOOT_READINGS')
        lua.execute("DROPS['6001'].dist=99999.0;DROPS['6002'].dist=2900.0")
        row = lua.eval('reading(20)')
        self.assertIn('collect=6002/collectable/near', row)
        for i in range(window + 1):
            row = lua.eval('reading(%d)' % (30 + 10 * i)) or row
        self.assertNotIn('collect=', row)

    def hunt_world(self):
        """A fight objective without a target: the hunt answers with Xenon 4242 at 1500 m."""
        lua, g = world(target=0, class_='none', subtype='destroy')
        lua.execute('''ENEMIES={'4242'}
          DROPS={['4242']={class='ship',dist=1500.0,enemy=true},['4343']={class='ship',dist=1000.0,enemy=true},
                 ['6001']={class='collectable',dist=700.0}}''')
        self.assertRegex(action(lua.eval('reading(10)')), r'^hunt_4242_')
        return lua, g

    def test_a_kill_of_the_hunts_prey_opens_the_loot_window(self):
        lua, g = self.hunt_world()
        lua.execute("GONE['4242']=true;ENEMIES={};LOOSE={'6001'}")
        row = lua.eval('reading(20)')
        self.assertEqual(action(row), 'collect_6001_autopilot_in_700')
        self.assertIn('collect=6001/collectable/near', row)

    def test_a_hunt_prey_within_fight_range_keeps_the_loot_aside(self):
        lua, g = self.hunt_world()
        lua.execute("GONE['4242']=true;ENEMIES={'4343'};LOOSE={'6001'}")
        row = lua.eval('reading(20)')
        self.assertRegex(action(row), r'^hunt_4343_')
        self.assertIn('collect=6001/collectable/near', row)

    def test_a_prey_that_was_not_hunted_at_the_last_reading_opens_nothing(self):
        lua, g = self.hunt_world()
        lua.execute("DROPS['4242'].dist=99999.0")                       # out of the hunt's range: the guidance flies
        self.assertEqual(action(lua.eval('reading(20)')), 'guidance_autopilot')
        lua.execute("GONE['4242']=true;ENEMIES={};LOOSE={'6001'}")       # destroyed far away, by someone else
        row = lua.eval('reading(30)') or ''
        self.assertNotIn('collect=', row)
        self.assertNotIn('autopilot:6001', base.values(g.calls))

    def test_the_active_objective_asking_for_a_pickup_looks_near_the_ship(self):
        lua, g = world(target=0, class_='none', subtype='plot')
        lua.execute('''C.GetActiveObjectiveType=function() return 'collect' end
          LOOSE={'6001'};DROPS={['6001']={class='collectable',dist=1000.0}}''')
        row = lua.eval('reading(10)')
        self.assertEqual(action(row), 'collect_6001_autopilot_in_1000')


class CollectNotTakenTests(unittest.TestCase):
    """What the collect rules leave to the others."""

    def test_a_ship_target_is_no_pickup(self):
        lua, g = world(class_='ship', subtype='escort', dist=300.0)
        row = lua.eval('reading(10)')
        self.assertEqual(action(row), 'follow')
        self.assertNotIn('collect=', row)

    def test_drops_near_the_ship_are_left_alone_without_a_kill_or_an_ask(self):
        lua, g = world(target=0, class_='none', subtype='patrol')
        lua.execute("LOOSE={'6001'};DROPS={['6001']={class='collectable',dist=300.0}}")
        row = lua.eval('reading(10)')
        self.assertEqual(action(row), 'guidance_autopilot')
        self.assertEqual(calls(g, 'autopilot'), [])

    def test_a_station_of_a_delivery_is_left_to_the_station_rule(self):
        lua, g = world(class_='station', subtype='deliver', dist=5000.0)
        row = lua.eval('reading(10)')
        self.assertIn('dock_start', action(row))
        self.assertNotIn('collect=', row)

    def test_without_a_ship_nothing_is_read(self):
        lua, g = world()
        lua.execute('C.GetPlayerOccupiedShipID=function() return 0ULL end')
        row = lua.eval('reading(10)')
        self.assertEqual(action(row), 'wait')
        self.assertNotIn('reader_error', row)


if __name__ == '__main__':
    unittest.main()
