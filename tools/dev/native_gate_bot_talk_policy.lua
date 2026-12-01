-- The talk driver's choice policy (data of tools/dev/native_gate_bot_talk.lua): which choices of the stock
-- conversations a person makes to move a mission on, which ones a person leaves alone, and which ones leave a talk.
-- Each entry names a choice by its text id {page, id}. The driver compares ReadText(page, id) with the dialog's
-- choices at run time, in the game's language, so this file holds no game text. The ids come from the checked
-- playbooks of the mission sweep (.local/mission-sweep/playbooks, 23 Nov) and the stock MD scripts' player choices
-- they cite (the section each one leads to is named in the comments).
--
-- An entry: {page, id, what[, times]}. what names the choice in the bot's row (talk pick ... what=<what>); times is how
-- often one talk may take it (once when left out: a question asked is not asked again; the hand-in lists come back
-- after each hand-over). A text with a placeholder ($AMOUNT$, $CREDITS$, %s) is matched by its words before the
-- placeholder; a long text is also found inside a longer choice, unless the entry says exact=true or its text begins
-- like a leave choice (a mission's own 'Goodbye.' is matched by the same words only).
local M=X4LAN_MISSION_BOT

-- Choices that move a mission on, best first: when the dialog offers several, the one higher in this list is taken.
-- Within one conversation the steps a playbook names in turn stay in that order (an early question can be what makes
-- the next choice selectable).
M.BOT_TALK_WANTED={
 -- The stock persons of the generic missions
 {30003,10005,'promotion'},               -- a faction representative or diplomat: the rank ceremony (playerreputation)
 {1002,14001,'distress_accept'},          -- a distress call: help (we_distress_call, section distresscall_accept)
 {30004,5401,'crew_transfer',2},          -- a crew member: off to the mission's station (rml_deliver_crew)
 {1002,3015,'come_aboard'},               -- a passenger: come on board (story_criminal, passenger_onboard)
 {30230,1021,'report_conman'},            -- the station manager: the short path (GMC_Improve_Station_Defences)
 {1002,3000413,'deliver_all',2},          -- the hand-in list: everything at once (GM_FindObject, story_hyperion)
 {30135,104,'deliver_ware',3},            -- the hand-in list: one ware (story_hyperion)
 {1002,3000412,'give_device'},            -- the head scientist: the device (story_hq_discovery, c_giveItems)
 {30135,120,'deliver_list',3},            -- the stock hand-in talk's list (npc_missions, c_giveItems_list)
 -- Fleet hand-overs (rml_deliver_fleet: transfer_accept, the mission's own text)
 {30212,120011,'fleet_transfer'},         -- the Paranid war's fleet (PAR_VS_HOL_Construct_Defence)
 {30004,5312,'fleet_transfer'},           -- the bomber for Scale Plate (story_covert_operations)
 -- Guild and war subscriptions (x4ep1_*_subscriptions): the start; the request and the questions are further down
 {1002,3000402,'war_start'},              -- war_subscribe_start_intro
 {1002,3000403,'guild_start'},            -- subscribe_start, on a later visit
 {1002,3020704,'guild_join'},             -- subscribe_start with the fee (Antigone guild, Scale Plate)
 {1002,3000407,'guild_join'},             -- subscribe_start with the fee (Teladi guild)
 {1002,3000404,'intro_done'},             -- war_intro_complete
 {1002,3021504,'war_join'},               -- the Split war's contact: war_intro_complete
 -- The mentor (x4ep1_mentor_subscription)
 {1002,3020102,'mentor_help'},            -- do_you_need_help
 {1002,3020105,'mentor_help'},            -- can_i_help
 -- story_diplomacy_intro, in the playbook's order
 {30202,701,'diplomacy_accept'},          -- Reen: conv_accept
 {30202,705,'diplomacy_accept'},          -- Dal: conv_accept
 {30202,710,'give_datapad'},              -- dipl_choice_givepad, with the datapad's name
 {30202,726,'dal_hq'},                    -- dal_hq_what_happened
 {30202,727,'dal_hq'},                    -- dal_hq_reed
 {30202,728,'dal_hq'},                    -- dal_hq_why_are_you_here
 {30202,729,'dal_hq_try'},                -- dal_hq_lets_try
 -- story_research_welfare_1 and _2
 {30222,1763,'drek_accept'},
 {30222,1761,'drek_you_know'},
 {30222,1764,'drek_go_on'},               -- the only choice of the second talk
 {30222,1801,'welfare_ask'},
 {30222,1831,'welfare_race'},             -- one per race, with the race's name
 -- story_unbihexium, in the playbook's order
 {30255,302550103,'courier_boarded'},
 {30255,302550105,'courier_help'},
 {30255,302550107,'courier_talk'},
 {30255,302550108,'courier_talk'},
 {30255,302550110,'courier_talk'},
 {30255,302550202,'relief_sobert'},       -- the only choice of the relief ship's talk (also gamestart dlc_mini_02)
 -- The pirate starts (gs_pirate1, gs_pirate2), in the playbooks' order
 {30287,1024,'casino_confirm'},
 {30287,1025,'casino_where'},
 {30287,1030,'shady_register'},
 {30287,1027,'casino_leave',exact=true},  -- the contact's own farewell, which moves the chain on (same words only)
 {30288,1021,'axiom_plan'},
 {30288,1023,'axiom_agree'},
 -- story_covert_operations, in the playbook's order
 {30227,30227002,'covert_followup'},      -- the invitation call: terran_invite_followup
 {30227,30227001,'covert_story'},         -- story_covert_operations (her room, Dal's room)
 {30227,30227101,'covert_intro'},
 {30227,30227102,'covert_continue'},
 {30227,30227104,'police_answer'},        -- the border check: answer_trader
 {30227,30227106,'saman_questions'},
 {30227,30227107,'saman_opinion'},        -- makes the bribe selectable
 {30227,30227110,'saman_bribe'},
 {30227,30227111,'saman_exit'},
 {30227,30227604,'covert_briefing'},
 {30227,30227605,'covert_decision'},      -- ch6_ter
 -- story_hyperion
 {30254,302540101,'huntress_ask'},
 {30254,302540102,'huntress_ask'},
 {30254,302540103,'huntress_ask'},
 {30254,302540104,'huntress_ask'},
 {30254,302540105,'huntress_ask'},
 {30254,302540106,'huntress_ask'},
 {30254,302540108,'huntress_accept'},     -- conv_accept
 {30254,302540201,'hyperion_home'},       -- choice_paranid
 -- story_timelines_epilogue, in the playbook's order
 {30294,302940306,'timelines_signals'},
 {30294,302940401,'timelines_signal'},
 {30294,302940501,'timelines_elaborate'},
 {30294,302940503,'timelines_elaborated'},
 {30294,302940504,'timelines_connect'},
 {30294,302940505,'timelines_look'},
 {30294,302940605,'timelines_mission'},
 {30294,302940607,'timelines_rescue'},
 {30294,302940608,'timelines_remembrance'},
 {30294,302940609,'timelines_trade'},
 -- terraforming (Boso Ta) and the HQ's warp
 {30500,10001,'terraforming_start'},
 {30500,10002,'terraforming_continue'},
 {30500,10005,'terraforming_profit'},
 {30500,10007,'terraforming_agree'},
 {30228,3005,'hq_warp'},
 {30228,3003,'hq_warp_confirm'},          -- hq_warp_beacon_confirm
 -- crisis_xenon_khaak_combo: accept, then confirm (never avoid or postpone: see M.BOT_TALK_AVOID)
 {30236,2003,'crisis_accept'},
 {30236,2005,'crisis_confirm'},
 -- story_paranid
 {30220,201,'paranid_followup'},          -- paranid_prerequisites_followup
 {30220,203,'paranid_accept'},            -- paranid_prerequisites_accept
 {30220,8032,'paranid_ready'},            -- uni_sink_confirm, esc_sink_confirm
 {30220,8120,'paranid_continue'},
 {30220,8216,'paranid_continue'},
 {30220,8217,'paranid_continue'},
 {30220,8210,'paranid_reservation'},
 {30220,8213,'paranid_continue'},
 {30220,10037,'paranid_confirm'},         -- tri_war_confirm
 {30220,9220,'paranid_time'},
 {30220,9222,'paranid_wrap_up'},
 -- story_boron, story_criminal, story_thefan, story_split, story_yaki
 {30253,30253501,'boron_experiment'},     -- conv_ch5_continue
 {30252,30252103,'criminal_sign_up'},
 {30252,30252203,'criminal_continue'},
 {30252,30252205,'criminal_continue'},
 {30252,30252302,'criminal_continue'},
 {30252,30252303,'criminal_continue'},
 {30252,30252304,'criminal_continue'},
 {30252,30252420,'criminal_payment'},
 {30252,30252454,'criminal_sure'},
 {30252,30252512,'criminal_help'},
 {30252,30252521,'criminal_help'},
 {30251,30251601,'fan_want_to_buy'},
 {30251,30251906,'fan_continue'},
 {30221,1052,'split_accept'},             -- story_split_accept
 {30221,4050,'split_ready'},              -- c_ready
 {30226,7033,'yaki_confirm'},
 -- Guild and war subscriptions: the request, then the question about the jobs (the start is above)
 {1002,3021001,'war_request'},            -- the Xenon wars
 {1002,3021101,'war_request'},
 {1002,3021201,'war_request'},
 {1002,3021301,'war_request'},
 {1002,3021401,'war_request'},
 {1002,3020501,'guild_request'},          -- the Antigone guild
 {1002,3020401,'guild_request'},          -- the Teladi guild
 {1002,3020703,'guild_request'},          -- Scale Plate
 {1002,3000406,'guild_request'},          -- subscribe_request_2
 {1002,3020702,'guild_request'},          -- subscribe_request_2 (Scale Plate)
 {1002,3000401,'jobs_question'},          -- war_subscribe_ask_intro, subscribe_ask_info
 {1002,3020701,'jobs_question'},          -- subscribe_ask_info (Scale Plate)
}

-- Choices never taken by the driver's fallbacks (a highlighted or first unknown choice): declines and postponements
-- that leave a mission waiting or make it fail, and the stock persons' errands (hiring, shops, squads, the way
-- somewhere), which open menus or change a person's post and never move a mission on.
M.BOT_TALK_AVOID={
 {1002,14002,'distress_decline'},
 {1002,3000405,'intro_stop'},             -- war_abort_intro, abort_intro
 {1002,3021505,'war_later'},
 {1002,3020103,'mentor_reject'},
 {30236,2002,'crisis_avoid'},
 {30236,2006,'crisis_cancel'},
 {30236,2007,'crisis_ask_postpone'},
 {30236,2008,'crisis_postpone'},
 {30202,702,'diplomacy_decline'},
 {30202,730,'dal_hq_later'},
 {30222,1762,'drek_no_time'},
 {30222,1766,'back_to_work'},
 {30255,302550104,'courier_decline'},
 {30255,302550109,'courier_later'},
 {30255,302550201,'relief_cancel'},
 {30227,30227003,'covert_busy'},
 {30254,302540107,'huntress_decline'},
 {30254,302540204,'hyperion_none'},
 {30220,202,'not_interested'},            -- story_paranid, story_split
 {30220,8031,'paranid_later'},
 {30220,8211,'paranid_nevermind'},
 {30220,8214,'paranid_no'},
 {30220,9221,'paranid_not_yet'},
 {30220,10039,'paranid_later'},
 {30228,3004,'hq_warp_abort'},
 {30253,30253502,'boron_not_ready'},
 {30252,30252102,'criminal_not_now'},
 {30252,30252513,'criminal_not_ready'},
 {30226,7034,'yaki_decline'},
 {30226,13032,'yaki_decline'},
 {30500,10008,'terraforming_disagree'},
 -- the stock persons' errands (conversations.xml, npc_*.xml, trade.xml, diplomacy.xml)
 {1002,12300,'ask_job_offer'},
 {1002,12008,'ask_the_way'},
 {1002,12010,'ask_how_to_find'},
 {1002,12020,'way_to'},                   -- 'way to' a person or a place, with its name filled in
 {1002,12021,'way_to_list'},
 {1002,3008,'work_somewhere_else'},
 {1002,3020,'cancel_transfer'},
 {1002,3106,'seminar'},
 {1002,12002,'ask_help'},
 {1002,12003,'ask_help'},
 {1002,2008,'leave_squad'},
 {1002,2009,'join_squad'},
 {1002,3019,'hand_inventory'},
 {1002,2033,'proceed_orders'},
 {1002,3016,'return_to_post'},
 {1001,1111,'information'},
 {1002,3200,'live_stream'},
 {1002,7000,'licences'},
 {1002,7001,'blueprints'},
 {1002,7003,'diplomat'},
 {1002,7004,'diplomacy_overview'},
 {1002,1051,'ship_details'},
 {1002,3017,'get_up'},
 {1002,3018,'fire'},
 {1002,15800,'fire'},
 {1002,2035,'normal_duties'},
 {1002,8008,'buy_ships'},
 {1002,8010,'upgrade_ship'},
 {1001,1113,'trade_offers'},
 {1002,20011,'trade_deals'},
 {30296,10001,'fire'},
 {30296,10002,'manage_ship'},
 {1002,12005,'surrender'},
 {1002,12009,'deliver_player'},
 {1002,12011,'drop_cargo'},
 {1002,2007,'eject_cargo'},
}

-- Choices that leave a talk (matched by the same words only): back to the section before, or the talk's end.
M.BOT_TALK_LEAVE={
 {1002,2,'goodbye'},
 {1002,20,'back'},
 {1002,21,'close'},
}

-- A sub-list with more choices (the stock persons' 'more options', the hand-in list's next page).
M.BOT_TALK_MORE={
 {1002,12025,'more'},
}
