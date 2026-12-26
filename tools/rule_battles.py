#!/usr/bin/env python3
"""Plays a short scripted battle for each battle rule, once per option, and checks that the option does what
it says (src/port/rules/rules.json). Every rule not under test is on this game's own answer.

Usage: tools/rule_battles.py [rule ...] [--out DIR] [--jobs N]
Needs the built port (--bin, default build/stadion; on Linux linked with -DCMAKE_EXE_LINKER_FLAGS=-rdynamic, so that a
roll can be forced for one function) and the ROM ($ROM), and on Linux without a screen xvfb-run. A battle takes a few
seconds. A working option without a battle here is reported."""
import concurrent.futures, json, os, pathlib, sys, tempfile

from rule_battle_kit import *  # noqa: F403
from rule_battles_movedata import BATTLES as MOVE_DATA, NO_BATTLE as MOVE_DATA_NONE
from rule_battles_counter import BATTLES as COUNTER
from rule_battles_flow import BATTLES as FLOW
from rule_battles_red_blue import BATTLES as RED_BLUE
from rule_battles_damage import BATTLES as DAMAGE
from rule_battles_smoves import BATTLES as STATUS_MOVES
from rule_battles_stadium0 import BATTLES as STADIUM0
from rule_battles_types import BATTLES as TYPES
from rule_battles_status import BATTLES as STATUS
from rule_battles_com import BATTLES as COM, NO_BATTLE as NO_BATTLE_COM

# rule: (the battle, what to look at, {option: what it should be})
BATTLES = {
    "hb.recharge_on_ko": (Battle(mon(MEWTWO, HYPER_BEAM), [mon(CATERPIE, SPLASH, level=5), idle], "m0", "m0"),
                          owes_recharge, {"no": False, "yes": True}),
    "hb.recharge_on_miss": (Battle(mon(MEWTWO, HYPER_BEAM), idle, "m0", "m0", Battle_RandomAccuracy=255),
                            owes_recharge, {"no": False, "yes": True}),
    "hb.recharge_on_sub_break": (Battle(mon(MEWTWO, HYPER_BEAM), mon(CATERPIE, SUBSTITUTE, level=50, **FAST), "m0", "m0"),
                                 owes_recharge, {"no": False, "yes": True}),
    # five strikes, the second breaks the Substitute
    "multi.sub_break_mid": (Battle(mon(SNORLAX, 31, atk=120), mon(CHANSEY, SUBSTITUTE, maxhp=200, hp=200, **FAST), "m0", "m0",
                                   Battle_Random_at_BattleEffect_MultiHit=3),
                            lambda s: s["1.rt.hp"] < 150, {"strikes_go_on": True, "move_ends": False}),
    "explosion.on_miss": (Battle([mon(SNORLAX, 153), idle], mon(CATERPIE, SUBSTITUTE, level=50, **FAST), "m0", "m0"),
                          lambda s: s["0.rt.hp"] > 0, {"survives_breaking_substitute": True, "always_faints": False}),
    # one Double Team leaves a sure move 191 of 255, or 168
    "stat.stage_table_accuracy": (Battle(mon(MEWTWO, SLASH), evasive, "m0", "m0", Battle_RandomAccuracy=180),
                                  b_hurt, {"general_table": False, "accuracy_table": True}),
    "acc.swift_always_hits/accuracy": (Battle(mon(MEWTWO, 129), evasive, "m0", "m0", Battle_RandomAccuracy=200),
                                       b_hurt, {"normal_roll": False, "ignores_stages": True}),
    "sub.blocks_status/sleep": (Battle(mon(MEWTWO, SPORE), behind_doll, "m0", "m0"),
                                lambda s: s["1.rt.status"] != 0, {"works": True, "fails": False}),
    "sub.blocks_status/paralysis": (Battle(mon(MEWTWO, 86), behind_doll, "m0", "m0"),
                                    lambda s: s["1.rt.status"] != 0, {"works": True, "fails": False}),
    "sub.blocks_leech_seed": (Battle(mon(MEWTWO, 73), behind_doll, "m0", "m0"),
                              flag(b("unk_4D"), 0x80), {"works": True, "fails": False}),
    "sm.disable_blocked_by_sub": (Battle(mon(MEWTWO, 50), behind_doll, "m0", "m0"),
                                  lambda s: s["1.rt.unk_52"] != 0, {"works": True, "fails": False}),
    "type.typeless_damage/struggle": (Battle(mon(MEWTWO, 165), mon(GENGAR, SPLASH), "m0", "m0"),
                                      b_hurt, {"normal": False, "typeless": True}),
    # base Speed 130: 65 of 256, or 51
    "crit.rate_formula": (Battle(mon(MEWTWO, 33, atk=300), mon(CHANSEY, SPLASH, maxhp=600, hp=600, **{"def": 100}), "m0", "m0",
                                 Battle_Random_at_Battle_CheckCriticalHit=60),
                          lambda s: s["1.rt.hp"] < 470, {"half_speed": True, "speed_plus_76": False}),
    "crit.focus_energy": (Battle(mon(MEWTWO, 116, 33, atk=300), mon(CHANSEY, SPLASH, maxhp=600, hp=600, **{"def": 100}),
                                 "m0 m1", "m0 m0", turns=2, Battle_Random_at_Battle_CheckCriticalHit=30),
                          lambda s: s["1.rt.hp"] < 470, {"quarters": False, "raises": True}),
    "dmg.last_damage_cleared_by_status_moves": (Battle(mon(SNORLAX, 116), mon(MEWTWO, SLASH, **FAST), "m0", "m0"),
                                                lambda s: s["dmg"] > 0, {"few_moves": True, "often": False}),
    # two turns of storing, and the target is in the air when Bide lets go
    "bide.vs_fly_dig_sub": (Battle(mon(SNORLAX, 117), mon(CHANSEY, 33, 19, **FAST), "m0 m0 m0", "m0 m0 m1", turns=3,
                                   Battle_Random_at_BattleEffect_Bide=0),
                            b_hurt, {"hits": True, "fails": False}),
    # 191 of 255 on the first turn, 143 on the second; then the last of three turns, 107 of 255
    "rampage.accuracy/thrash": (Battle(mon(SNORLAX, 37, atk=100), mon(CHANSEY, DOUBLE_TEAM, 156, **FAST), "m0 m0", "m0 m1",
                                       turns=2, Battle_RandomAccuracy=150).also(
                                    Battle(mon(SNORLAX, 37, atk=20), mon(CHANSEY, DOUBLE_TEAM, SPLASH, maxhp=900, hp=900, **FAST),
                                           "m0 m0 m0", "m0 m1 m1", turns=3, Battle_RandomAccuracy="0,0,150",
                                           Battle_Random_at_BattleEffect_Thrash=0)),
                                lambda s: (b_hurt(s), s["also"][0]["1.rt.hp"] < s["also"][0]["all"][-2]["1.rt.hp"]),
                                {"compounds": (False, False), "fresh": (True, True)}),
    "rampage.accuracy/rage": (Battle(mon(SNORLAX, 99, atk=100), mon(CHANSEY, DOUBLE_TEAM, 156, **FAST), "m0 m0", "m0 m1",
                                     turns=2, Battle_RandomAccuracy=150),
                              b_hurt, {"compounds": False, "fresh": True}),
    # Snorlax sleeps from Rest on the bench when a puts Chansey to sleep
    "slp.clause": (Battle(mon(MEWTWO, SPORE, SPLASH, **FAST), [mon(SNORLAX, 156, hp=100), mon(CHANSEY, SPLASH)],
                          "m1 m1 m0", "m0 s1 m0", turns=3), lambda s: s["1.rt.species"] == CHANSEY and s["1.rt.status"] != 0,
                   {"off": True, "on": False, "rest_counts": False, "rest_does_not_count": True}),
    # Chansey sleeps on the bench, Snorlax has just used Hyper Beam
    "slp.recharge_cleared_by_sleep": (Battle(mon(MEWTWO, SPORE, SPLASH, hp=700, maxhp=700),
                                             [idle, mon(SNORLAX, HYPER_BEAM, atk=50, **FAST)], "m0 m1 m0", "m0 s1 m0", turns=2),
                                      b_owes_recharge, {"always_cancelled": False, "kept_if_clause_blocks": True}),
    "slp.duration": (Battle(mon(SNORLAX, SPORE), mon(CHANSEY, SPLASH, **FAST), "m0", "m0", Battle_Random_at_BattleEffect_Sleep=7),
                     b("status"), {"one_to_seven": 7, "one_to_three": 3}),
    "sec.blizzard": (Battle(mon(MEWTWO, 59, spc=100), idle, "m0", "m0", Battle_Random_at_BattleEffect_SecondaryStatusChance=50),
                     lambda s: s["1.rt.status"] != 0, {"chance_30_percent": True, "chance_10_percent": False}),
    # a paralysis roll of 63 (25% is 64 of 256), then Flamethrower's burn on 25 (10% is 25.6); without paralysis, a burn
    # on 27 (11% is 28.2)
    "rng.chances": (Battle(mon(MEWTWO, 53, spc=100, status=64), idle, "m0", "m0", Battle_Random_at_Battle_CheckMonCanAct=63,
                           Battle_Random_at_BattleEffect_SecondaryStatusChance=25).also(
                        Battle(mon(MEWTWO, 53, spc=100), idle, "m0", "m0",
                               Battle_Random_at_BattleEffect_SecondaryStatusChance=27)),
                    lambda s: (b_hurt(s), s["1.rt.status"] != 0, s["also"][0]["1.rt.status"] != 0),
                    {"x_of_256": (True, True, False), "one_less": (True, False, False), "exact": (False, False, False),
                     "side_effects_one_more": (False, False, True)}),
    "rng.chances_confusion": (Battle(mon(MEWTWO, 60, spc=100), idle, "m0", "m0", Battle_Random_at_BattleEffect_ConfuseChance=25),
                              flag(b("unk_4C"), 0x80), {"yes": False, "no": True}),
    # Growl twice
    "acc.one_in_256_miss": (Battle(mon(MEWTWO, 45), idle, "m0 m0", "m0 m0", turns=2, Battle_RandomAccuracy="255,255,0"),
                            b("stage_atk"), {"yes": 7, "almost_never": 6, "no": 5}),
    "stat.stage_recalc_reapplies_status/paralysis": (Battle(mon(MEWTWO, 14, status=64), idle, "m0", "m0"),
                                                     lambda s: s["0.rt.spd"] < s["0.rt.unk_3C"] // 5,
                                                     {"any_change_repeats": True, "one_cut": False}),
    "stat.stage_recalc_reapplies_status/burn": (Battle(mon(MEWTWO, 97, status=16), idle, "m0", "m0"),
                                                lambda s: s["0.rt.atk"] < s["0.rt.unk_38"] // 3,
                                                {"any_change_repeats": True, "one_cut": False}),
    "stat.accuracy_drop_recuts_status": (Battle(mon(MEWTWO, DOUBLE_TEAM, status=64), idle, "m0", "m0"),
                                         lambda s: s["0.rt.spd"] < s["0.rt.unk_3C"] // 5,
                                         {"changed_pokemon": True, "no": False}),
    # Stomp without a flinch, right after the target's Hyper Beam
    "fln.clears_recharge": (Battle(mon(SNORLAX, 23), mon(CHANSEY, HYPER_BEAM, atk=20, **FAST), "m0", "m0",
                                   Battle_Random_at_BattleEffect_Flinch=255),
                            b_owes_recharge, {"every_hit": False, "never": True}),
    # Gengar would be at +2 evasion, but cannot move
    "type.immunity_applies_to_trapping": (Battle(mon(MEWTWO, 35), mon(GENGAR, DOUBLE_TEAM), "m0 m0", "m0 m0", turns=2),
                                          b("stage_eva"), {"held": 7, "not_held": 9}),
    "sm.haze_cures_user": (Battle(mon(MEWTWO, 114, status=8), idle, "m0", "m0"),
                           lambda s: s["0.rt.status"] == 0, {"no": False, "yes": True}),
    "psn.toxic_rest": (Battle(mon(SNORLAX, SPLASH, 156), mon(CHANSEY, 92, SPLASH, **FAST), "m0 m1", "m0 m1", turns=2),
                       flag(a("unk_4E"), TOXIC), {"counter_survives": True, "counter_ends": False}),
    "heal.rest_no_stat_fix": (Battle(mon(SNORLAX, 156, status=16, hp=50), idle, "m0", "m0"),
                              lambda s: s["0.rt.atk"] == s["0.rt.unk_38"], {"cut_stays": False, "cut_undone": True}),
    "sm.transform_ditto_block": (Battle(mon(DITTO, 144, **FAST), mon(DITTO, 144, SPLASH), "m0", "m1"),
                                 flag(a("unk_4E"), TRANSFORMED), {"allowed": True, "blocked": False}),
}
BATTLES.update(STADIUM0)
BATTLES.update(RED_BLUE)
BATTLES.update(TYPES)
BATTLES.update(MOVE_DATA)
BATTLES.update(DAMAGE)
BATTLES.update(STATUS)
BATTLES.update(COUNTER)
BATTLES.update(STATUS_MOVES)
BATTLES.update(FLOW)

NO_BATTLE = {
    "rng.generator": "a scripted battle forces every roll",
    "rng.crit_vs_accuracy_streams": "a scripted battle forces every roll",
    "ai.trainer_specific_picks": "a scripted battle's teams are fixed",
    "ai.wrong_move_accuracy_index": "a scripted battle's teams are fixed",
    "ui.starter_pikachu": "it can only be heard",
    **MOVE_DATA_NONE,
    "pp.struggle_counts_ppup_bits": "it is in the player's move menu, which a scripted battle skips",
}
BATTLES.update(COM)
NO_BATTLE.update(NO_BATTLE_COM)


def main():
    args = sys.argv[1:]
    option = lambda name, default: args[args.index(name) + 1] if name in args else default  # noqa: E731
    binary = os.path.abspath(option("--bin", str(ROOT / "build/stadion")))
    out = pathlib.Path(option("--out", None) or tempfile.mkdtemp(prefix="rule_battles_")).absolute()
    values = {option(n, None) for n in ("--bin", "--out", "--jobs")}
    wanted = [x for x in args if not x.startswith("--") and x not in values]

    failed, jobs = 0, []
    for rule in json.loads((ROOT / "src/port/rules/rules.json").read_text(encoding="utf-8"))["rules"]:
        keys = [o["id"] for o in rule["options"]]
        if wanted and rule["id"] not in wanted:
            continue
        expected = BATTLES[rule["id"]][2] if rule["id"] in BATTLES else {}
        if rule["id"] in NO_BATTLE:
            print(f"none {rule['id']}: {NO_BATTLE[rule['id']]}")
            continue
        if set(expected) != set(keys):
            print(f"FAIL {rule['id']}: no battle for {sorted(set(keys) - set(expected))}")
            failed += 1
        jobs += [(rule["id"], key) for key in expected]

    def run(job):
        rule, key = job
        battle, look, expected = BATTLES[rule]
        try:
            where, setting = out / rule.replace("/", "_") / key, f"{rule}={key}"
            if isinstance(battle, tuple):  # several battles, one result each
                got = tuple(look(play(where / str(n), binary, one, setting)) for n, one in enumerate(battle))
            else:
                got = look(play(where, binary, battle, setting))
        except Exception as e:  # the game did not get that far
            got = f"{type(e).__name__}: {e}"
        return rule, key, got, expected[key]

    with concurrent.futures.ThreadPoolExecutor(int(option("--jobs", 4))) as pool:
        for rule, key, got, want in pool.map(run, jobs):
            failed += got != want
            print(f"{'ok  ' if got == want else 'FAIL'} {rule}={key}" + ("" if got == want else f": {got}, expected {want}"))
    print(f"{len(jobs)} battles, {failed} failed ({out})")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
