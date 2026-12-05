/* gate.pilot_present_hud_zone(on) (native_gate_pilot_present_hud_zone): on a client of slot 2..N the UI's zone scanners
 * hold that slot's zone in its presentation scope, so the HUD has a target element for every object around that player
 * (lockstep_pilot_hud_zone.h). Before gate.pilot_present; 1 = set (on: the pins hold). On every client, client 1 too, the
 * scanners' event handlers (slots 114/118) go to the module's: they hold the simulation's RNG word on every client alike
 * and run no rescan another player's highway asked for; client 1 presents as X4 does otherwise. */
static int lua_pilot_present_hud_zone(lua_State *L) {
    const double on=p_lua_tonumber(L,1);int ok=accept_ui() && (on==0.0 || on==1.0);
    if(ok && pres_armed) ok=phz_asked==(int)on;           /* an identical rerun after a UI reload */
    else if(ok) {                                        /* the first arming: counters from 0 */
        if(on==1.0) ok=phz_pins() && phz_events_install();
        else phz_events_uninstall();
        if(ok) phz_reset();
    }
    if(ok) {phz_asked=(int)on;phz_on=(int)on && stats.slot>=2;}
    p_lua_pushnumber(L,ok);return 1;
}
