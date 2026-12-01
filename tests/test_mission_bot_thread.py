"""Rule thread (tools/dev/native_gate_bot_thread.lua). Mocked: tests/mission_bot_harness.py."""
import unittest

from mission_bot_harness import bot, calls


# A thread (900) and its submissions (901 has an objective at the ship 777, 902 waits: no objective, no target), listed
# by GetNumMissions in the order of MISSIONS, as the map's list gives them (thread type at 5, hasobjective at 23,
# threadmissionid at 24). SetActiveMission on a submission makes it X4's active one when W.accept; on a thread it leaves
# X4's active submission as it was.
THREAD_WORLD = r'''
      local function key(m)
        return tostring(m):match('(%d+)') or '0'
      end
      BYID={}
      MISSIONS={
        {id='900',name='Thread',thread='sequential',maintype='generic',subtype='fight'},
        {id='901',name='First',parent='900',maintype='generic',subtype='destroy'},
        {id='902',name='Second',parent='900',maintype='generic',subtype='deliver'},
      }
      OBJ={['900']={text='',cur=0,max=0,target=0},
           ['901']={text='Destroy the targets',cur=0,max=3,target=777},
           ['902']={text='',cur=0,max=0,target=0}}
      SUBS={['900']={'901','902'}}
      ACTIVE='0'
      function index_missions()
        BYID={}
        for _,m in ipairs(MISSIONS) do
          BYID[m.id]=m
        end
      end
      index_missions()
      local function has_objective(k)
        return OBJ[k]~=nil and OBJ[k].text~=''
      end
      env.GetMissionDetails=function(i)
        local m=type(i)=='number' and MISSIONS[i] or nil
        if not m then
          return nil
        end
        return m.id,m.name,'',1,m.thread or '',m.maintype,m.subtype,'','argon',0,'',nil,nil,nil,nil,nil,-1,nil,true,false,
          nil,0,has_objective(m.id),m.parent or 0
      end
      C.GetMissionIDDetails=function(m)
        local k=key(m)
        local mission=BYID[k] or {}
        return {threadType=mission.thread or '',hasObjective=has_objective(k),mainType=mission.maintype,
                subType=mission.subtype,missionName=mission.name,activeBriefingStep=0,numBriefingObjectives=0,
                threadMissionID=(tonumber(mission.parent) or 0)+0ULL}
      end
      C.GetMissionIDObjective2=function(m)
        local o=OBJ[key(m)] or {text='',cur=0,max=0,target=0}
        return {objectiveText=o.text,curProgress=o.cur,maxProgress=o.max,numTargets=o.target==0 and 0 or 1}
      end
      C.GetMissionIDObjectiveTarget=function(m,i)
        local o=OBJ[key(m)]
        if i==1 and o then
          return o.target+0ULL
        end
        return 0ULL
      end
      C.GetNumMissionThreadSubMissions=function(m)
        local list=SUBS[key(m)]
        return list and #list or 0
      end
      C.GetMissionThreadSubMissions=function(buffer,count,m)
        local list=SUBS[key(m)] or {}
        for i,id in ipairs(list) do
          if i<=count then
            buffer[i-1]=tonumber(id)
          end
        end
        return math.min(count,#list)
      end
      C.GetActiveMissionID=function() return tonumber(ACTIVE)+0ULL end
      C.SetActiveMission=function(m)
        note('active:'..tostring(m))
        local k=key(m)
        if W.accept and not SUBS[k] then
          ACTIVE=k
        end
        return true
      end
'''


def thread_bot(extra='', **world):
    world.setdefault('accept', True)
    return bot(THREAD_WORLD + extra, **world)


class ThreadPickTests(unittest.TestCase):
    """The thread's active submission is the one played: set active as the map's button does, then played by the
    rule that fits it."""

    def test_the_thread_sets_its_submission_with_an_objective_active_then_plays_it(self):
        lua, g = thread_bot()
        row = lua.eval('reading(10)')
        self.assertIn('action=thread=900_activate_sub=901_of=2', row)
        self.assertEqual(calls(g, 'active'), ['active:900ULL', 'active:901ULL'])
        row = lua.eval('reading(20)')
        self.assertIn('action=thread=900_sub=901_rule=approach_progress=0/3_target=777/ship', row)
        self.assertTrue(row.split(' objective=')[0].endswith('_autopilot'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        self.assertEqual(calls(g, 'active'), ['active:900ULL', 'active:901ULL'])    # active: not asked again

    def test_the_submission_x4_made_active_is_played_without_asking(self):
        lua, g = thread_bot("ACTIVE='902';OBJ['902']={text='Fly to the sector',cur=0,max=0,target=0}")
        row = lua.eval('reading(10)')
        self.assertIn('action=thread=900_sub=902_rule=place_progress=0/0_target=0/none', row)
        self.assertIn('guidance_autopilot', row)
        self.assertEqual(calls(g, 'active'), ['active:900ULL'])                    # the bot's own first call only
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])

    def test_volatile_reader_words_stay_out_of_the_action(self):
        extra = r'''
          X4LAN_MISSION_BOT.BOT_ROW_VOLATILE={distance=true,speed=true}
          X4LAN_MISSION_BOT.reader{name='zz_test_speed',order=99,read=function(ctx)
            ctx.row_extra[#ctx.row_extra+1]='speed='..tostring(ctx.readings)
            ctx.row_extra[#ctx.row_extra+1]='zz_kept=1'
          end}
          ACTIVE='901'
        '''
        lua, g = thread_bot(extra)
        try:
            row = lua.eval('reading(10)')
            action = row.split(' action=')[1]
            self.assertIn('zz_kept=1', action)
            self.assertNotIn('speed=', action)
        finally:
            lua.execute("for i=#X4LAN_MISSION_BOT.readers,1,-1 do "
                        "if X4LAN_MISSION_BOT.readers[i].name=='zz_test_speed' then "
                        "table.remove(X4LAN_MISSION_BOT.readers,i) end end")

    def test_a_fight_submission_is_handed_to_the_fight_rule(self):
        lua, g = thread_bot("ACTIVE='901'", dist=800.0)
        row = lua.eval('reading(10)')
        self.assertIn('rule=fight', row)
        self.assertRegex(row, r'action=thread=900_sub=901_\S*fire')
        self.assertIn('target:777ULL', calls(g, 'target'))

    def test_a_waiting_submission_listed_first_plays_its_thread_s_active_one(self):
        extra = r'''
          MISSIONS={MISSIONS[3],MISSIONS[1],MISSIONS[2]}
        '''
        lua, g = thread_bot(extra)
        row = lua.eval('reading(10)')
        self.assertIn('MT_BOT mission=902 ', row)
        self.assertEqual(calls(g, 'active'), ['active:902ULL', 'active:901ULL'])   # the bot's first call: the waiting one
        self.assertIn('action=thread=900_activate_sub=901_of=2', row)
        self.assertIn('action=thread=900_sub=901_rule=approach', lua.eval('reading(20)'))

    def test_the_next_submission_is_followed_when_x4_activates_it(self):
        lua, g = thread_bot("ACTIVE='901'")
        self.assertIn('sub=901', lua.eval('reading(10)'))
        lua.execute("SUBS['900']={'902'};ACTIVE='902'")           # 901 ended: remove_mission activate="next"
        row = lua.eval('reading(20)')
        self.assertIn('action=thread=900_wait_sub=902_no_objective', row)   # its objective is not set yet
        lua.execute("OBJ['902']={text='Fly to the sector',cur=0,max=0,target=0}")
        row = lua.eval('reading(30)')
        self.assertIn('action=thread=900_sub=902_rule=place', row)
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])               # the guidance only once it has one

    def test_a_submission_that_is_a_thread_is_opened(self):
        extra = r'''
          MISSIONS[#MISSIONS+1]={id='910',name='Inner',parent='900',thread='sequential',maintype='generic',subtype='x'}
          MISSIONS[#MISSIONS+1]={id='911',name='Inner first',parent='910',maintype='generic',subtype='destroy'}
          index_missions()
          OBJ['911']={text='Destroy',cur=1,max=2,target=777}
          SUBS['900']={'910'}
          SUBS['910']={'911'}
        '''
        lua, g = thread_bot(extra)
        self.assertIn('action=thread=900_activate_sub=911_of=1', lua.eval('reading(10)'))

    def test_a_thread_without_submissions_waits(self):
        lua, g = thread_bot("SUBS['900']={}")
        lua.execute("MISSIONS={MISSIONS[1]}")
        row = lua.eval('reading(10)')
        self.assertIn('action=thread=900_wait_no_submission', row)
        self.assertEqual(calls(g, 'toggle'), [])                   # no guidance flight in circles


class ThreadNoObjectiveTests(unittest.TestCase):
    """A submission without an objective is never played nor set active: the bot waits."""

    def assert_still(self, g):
        self.assertEqual(calls(g, 'toggle'), [])                   # no guidance flight
        self.assertEqual(calls(g, 'autopilot'), [])
        self.assertEqual(calls(g, 'target'), [])
        self.assertEqual(calls(g, 'aim:2'), [])                    # the guns never on

    def test_x4_s_active_submission_without_an_objective_waits(self):
        lua, g = thread_bot("OBJ['901']={text='',cur=0,max=0,target=0};ACTIVE='902'")
        rows = [lua.eval('reading(%d)' % tick) for tick in range(10, 110, 10)]
        self.assertIn('action=thread=900_wait_sub=902_no_objective', rows[0])
        self.assert_still(g)
        self.assertEqual(calls(g, 'active'), ['active:900ULL'])    # the bot's own first call only

    def test_a_waiting_submission_with_fight_words_is_not_hunted(self):
        extra = r'''
          MISSIONS[3].subtype='destroy'
          OBJ['901']={text='',cur=0,max=0,target=0}
          ACTIVE='902'
        '''
        lua, g = thread_bot(extra, dist=800.0, enemy=True)
        rows = [lua.eval('reading(%d)' % tick) for tick in range(10, 60, 10)]
        self.assertIn('wait_sub=902_no_objective', rows[0])
        self.assert_still(g)

    def test_the_autopilot_of_the_last_submission_ends_while_waiting(self):
        lua, g = thread_bot("ACTIVE='901'")
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        lua.execute("SUBS['900']={'902'};ACTIVE='902'")
        self.assertIn('wait_sub=902_no_objective', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777', 'autopilot_stop'])


class ThreadNotTakenTests(unittest.TestCase):
    """Missions that are no thread, and submissions under way, are left to the other rules."""

    def test_a_submission_under_way_is_played_by_the_other_rules(self):
        lua, g = thread_bot("MISSIONS={MISSIONS[2],MISSIONS[1],MISSIONS[3]};ACTIVE='901'")
        row = lua.eval('reading(10)')
        self.assertIn('MT_BOT mission=901 ', row)
        self.assertIn('action=autopilot ', row)
        self.assertNotIn('thread=', row)

    def test_an_ordinary_mission_is_not_taken(self):
        lua, g = bot()
        row = lua.eval('reading(10)')
        self.assertIn('action=autopilot ', row)
        self.assertNotIn('thread=', row)

    def test_an_ordinary_mission_with_the_thread_mocks_is_not_taken(self):
        extra = r'''
          MISSIONS={{id='950',name='Plain',maintype='generic',subtype='destroy'}}
          index_missions()
          OBJ['950']={text='Destroy',cur=0,max=1,target=777}
        '''
        lua, g = thread_bot(extra)
        row = lua.eval('reading(10)')
        self.assertIn('action=autopilot ', row)
        self.assertNotIn('thread=', row)


class ThreadFeedbackTests(unittest.TestCase):
    """A submission X4 does not make active is passed over; a parallel thread's still one makes room for the next."""

    def test_a_submission_x4_does_not_activate_is_passed_over_for_another_with_an_objective(self):
        extra = r'''
          MISSIONS[#MISSIONS+1]={id='903',name='Third',parent='900',maintype='generic',subtype='deliver'}
          index_missions()
          OBJ['903']={text='Fly to the sector',cur=0,max=0,target=0}
          SUBS['900']={'901','902','903'}
        '''
        lua, g = thread_bot(extra, accept=False)
        self.assertIn('activate_sub=901', lua.eval('reading(10)'))
        self.assertIn('sub=901_rule=approach', lua.eval('reading(20)'))     # played meanwhile
        lua.eval('reading(30)')
        self.assertIn('action=thread=900_pass_sub=901_not_active', lua.eval('reading(40)'))
        self.assertIn('action=thread=900_activate_sub=903_of=3', lua.eval('reading(50)'))
        # 902 has no objective: never set active
        self.assertEqual(calls(g, 'active'), ['active:900ULL', 'active:901ULL', 'active:903ULL'])

    def test_after_a_pass_the_waiting_submission_is_not_activated(self):
        lua, g = thread_bot(accept=False)
        rows = [lua.eval('reading(%d)' % tick) for tick in range(10, 110, 10)]
        self.assertIn('activate_sub=901', rows[0])
        self.assertFalse(any(row and 'pass_sub' in row for row in rows))    # no other with an objective
        self.assertIn('sub=901_rule=approach', rows[1])                     # 901 is played on
        self.assertEqual(calls(g, 'active'), ['active:900ULL', 'active:901ULL'])

    def test_a_rotated_parallel_thread_s_still_submission_makes_room_for_the_next(self):
        extra = r'''
          MISSIONS[1].thread='parallel'
          OBJ['902']={text='Deliver',cur=0,max=1,target=0}
          ACTIVE='901'
          X4LAN_MISSION_BOT.BOT_THREAD_STALL=2
          X4LAN_MISSION_BOT.BOT_THREAD_ROTATE['900']=true
        '''
        lua, g = thread_bot(extra, dist=800.0)                  # arrived: fighting at 800 m, progress stays 0/3
        lua.eval('reading(10)')
        lua.eval('reading(20)')
        self.assertRegex(lua.eval('reading(30)'), r'action=thread=900_sub=901_rule=fight\S*_pass_sub=901_still')
        self.assertIn('action=thread=900_activate_sub=902_of=2', lua.eval('reading(40)'))

    def test_a_parallel_thread_not_named_for_rotation_is_never_switched(self):
        extra = r'''
          MISSIONS[1].thread='parallel'
          OBJ['902']={text='Choose the other ending',cur=0,max=1,target=0}
          ACTIVE='901'
          X4LAN_MISSION_BOT.BOT_THREAD_STALL=2
        '''
        lua, g = thread_bot(extra, dist=800.0)
        rows = [lua.eval('reading(%d)' % tick) for tick in range(10, 210, 10)]
        self.assertFalse(any(row and 'pass_sub' in row for row in rows))
        self.assertEqual(calls(g, 'active'), ['active:900ULL'])

    def test_a_long_flight_is_not_a_stall(self):
        extra = r'''
          MISSIONS[1].thread='parallel'
          OBJ['902']={text='Deliver',cur=0,max=1,target=0}
          ACTIVE='901'
          X4LAN_MISSION_BOT.BOT_THREAD_STALL=2
          X4LAN_MISSION_BOT.BOT_THREAD_ROTATE['900']=true
        '''
        lua, g = thread_bot(extra, dist=90000.0)
        rows = []
        for tick in range(10, 210, 10):
            lua.execute('W.dist=W.dist-4000')                    # the autopilot closes in across the sector
            rows.append(lua.eval('reading(%d)' % tick))
        self.assertFalse(any(row and 'pass_sub' in row for row in rows))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        self.assertEqual(calls(g, 'active'), ['active:900ULL'])

    def test_a_sequential_thread_s_submission_is_never_passed_for_standing_still(self):
        extra = r'''
          OBJ['902']={text='Deliver',cur=0,max=1,target=0}
          ACTIVE='901'
          X4LAN_MISSION_BOT.BOT_THREAD_STALL=2
        '''
        lua, g = thread_bot(extra, dist=9000.0)
        rows = [lua.eval('reading(%d)' % tick) for tick in range(10, 110, 10)]
        self.assertFalse(any(row and 'pass_sub' in row for row in rows))
        self.assertEqual(calls(g, 'active'), ['active:900ULL'])


class ThreadStateTests(unittest.TestCase):
    """The bot's per-mission fields are kept per submission: a new submission's hand-in gives again, an old one's not."""

    def test_the_give_cheat_is_per_submission(self):
        extra = r'''
          MISSIONS[2].subtype='deliver'
          OBJ['901']={text='Deliver the wares',cur=0,max=4,target=0}
          OBJ['902']={text='Deliver more',cur=0,max=4,target=0}
          W.delivery={{'energycells',4}}
          ACTIVE='901'
        '''
        lua, g = thread_bot(extra)
        row = lua.eval('reading(10)')
        self.assertIn('give_energycells=6_cargo', row)
        lua.execute("ACTIVE='902'")
        self.assertIn('sub=902', lua.eval('reading(20)'))
        lua.execute("ACTIVE='901'")
        lua.eval('reading(30)')
        self.assertEqual(calls(g, 'ui:BotGive'), ['ui:BotGive:energycells=6:cargo'] * 2)

    def test_a_submission_played_as_the_bot_s_own_mission_gets_its_own_fields(self):
        extra = r'''
          OBJ['901']={text='Deliver the wares',cur=0,max=4,target=0}
          OBJ['902']={text='Deliver more',cur=0,max=4,target=0}
          MISSIONS[2].subtype='deliver'
          W.delivery={{'energycells',4}}
          ACTIVE='901'
        '''
        lua, g = thread_bot(extra)
        self.assertIn('sub=901', lua.eval('reading(10)'))
        lua.execute("MISSIONS={MISSIONS[3]};ACTIVE='902'")          # the thread entry left the list: 902 is the newest
        row = lua.eval('reading(20)')
        self.assertIn('MT_BOT mission=902 ', row)
        self.assertIn('thread_fields=902', row)
        self.assertNotIn('thread=900', row)
        # 902's hand-in gives its wares again (the same ware as 901's), at the next reading: the module gives before
        # the readers run
        lua.eval('reading(30)')
        self.assertEqual(calls(g, 'ui:BotGive'), ['ui:BotGive:energycells=6:cargo'] * 2)
        lua.eval('reading(40)')
        self.assertEqual(calls(g, 'ui:BotGive'), ['ui:BotGive:energycells=6:cargo'] * 2)


if __name__ == '__main__':
    unittest.main()
