# Shooting slice, PARKED 2026-11-22 (worktree F:\wt\fleet-integ, branch feat/fleet-integration)
Commit 7e2d978 "WIP shooting (parked)": pure logic + tests + INI knob only. test_defend 105 pass / 0 fail; `build.ps1 -Mod MSFleet` exit 0. mb_escort.hpp glue NOT touched.

## STANDING USER RULE
Escort detaches from the escorted ship ONLY when someone in the group (escorted ship or any escort) gets attacked; otherwise it stays in its slot, never chases enemies/stations, fires only at enemies threatening a group member (nearest first, no stations, hull>0, mobile); after the threat is gone (killed / out of range / give-up) it returns to its slot. Detection signal TBD in the survivability plan (hull/shield drop, TargettedBy/IsShipInCombat, enemy within attack distance / CurrentTask=ATTACK).

## Done (in 7e2d978, mods\MSFleet\mb_defend.hpp, tests\test_defend.cpp)
- df_pick_nearest(th, cur, black, max_followed_m, &kept): nearest by escort's OWN d_self, hysteresis max(25 m, 15% of cur d), blacklist ids, excludes hull<=0 and mobile=false (stations). df_step uses it in INSLOT/RETURN/ENGAGE (no more lock on a farther target; old test "keep 7" changed to 8). DfOut.kept.
- DfThreat.hull (default 1) + .mobile (default true); DfRow.hull; df_merge carries hull; own distance/rel come from the escort's own rows (merge tested).
- Give-up: DfProg + df_prog_update (no hull drop 15 s while firing = 1; engaged firing > 60 s = 2; target change resets), df_nohit_due (8 s aimed fire no hit), blacklist add/prune/filter (180 s). Constants DF_* named.
- df_fire_ok(target, ang<=5 deg, d<=700 m); df_standoff_off; df_orbit_goal (approach until d<=R+20, then circle radius R in horizontal plane, dps, deterministic dir flip 4..7 s via df_flip_s).
- INI escort_fight_standoff_m (default 300, 50..2000) in mb_config.hpp + mb_logic.hpp (setting bound). Only the knob; not used by glue yet.

## NOT done
- ALL glue in mb_escort.hpp block 9a: pass hull from MsEnemy.hull into DfRow; blacklist map in EscSt + df_black_filter before df_step; DfProg per escort (reset in esc_fire_stop / re-register); give-up path (ms_ship_fire false + blacklist + log `PROBE fight giveup`); use df_orbit_goal for pt; use df_fire_ok instead of df_fire_wanted (di.weapon_range_m no longer the gate; log `msc=`); re-issue move job only if goal moved >40 m (fight: pass band 20 to fl_esc_decide, gap ~2 s); PROBE lines: `first_fire`, `hit?`, `kill?`, `nohit`, `phase=approach|orbit dir=+-1`, `pick=nearest|keep`, `so=`; INI escort_fight_orbit_dps (default 12, 1..90) not added.
- Facing: Fleet has no face-point API (move_start approach_rock faces travel dir; face_rock is rock-only). Needs ShipControl point-face or alternate sweep+fire. Unverified.
- Old df_approach_off returns zero inside the stand-off, so escort at d=118 had pt = own position -> HOLD (cause of "barely moves", (c)). Replace by orbit/approach above.
- Retarget hysteresis already in fl_esc_decide (shift > 2*band, gap). Detour-timeout cancel (mb_escort ~line 297) already does NOT reset s.df.
- Attacker flag: MsEnemy.pad not filled yet (MSCore will add flags: bit0 hull>0, bit1 moved, bits 8-15 CurrentTask). No CB_ATTACKER use yet.

## Findings
- d=118 vs PROBE enemies 255: not a bug. PROBE enemies d is from the FOLLOWED ship (ms_enemies_near(tsid)); PROBE fight d is from the escort (own rows). Old pick used d_followed + lock, so the 76 m enemy 189599 was ignored.
- Enemy 41303 sat at hull=0 (dead/dying, still in the scan) -> escort fired at it forever. Stations are never in enemies_near (EnemyShipObject only).
- Bullets fall short at ~400 m: raw_per_m=65536 confirmed (game-map-world-net.md:23, game-map-ai.md:205), speed x lifetime / 65536 = 600 m consistent. Likely cause = AIM: bullets unguided (63 ticks flight at 420 m, target ~80 m/s), 5 deg gate uses the target's current position, no lead. TODO: lead from successive rel samples, or fire at <=300 m orbit. User-observed reach 700 m. Measurement idea: read BulletManager.Bullets (Velocity, Location, RemainingLifetime) while firing.
