"""Battles for the rules about stats, critical hits, damage and accuracy (tools/rule_battles.py)."""
from rule_battle_kit import *  # noqa: F403
from rule_battles_stadium0 import BIG, SAME_DAMAGE, lost

TACKLE, SURF, ICE_BEAM, SWIFT, STOMP, EXPLOSION, HORN_DRILL, DOUBLE_KICK = 33, 57, 58, 129, 23, 153, 32, 24
HI_JUMP_KICK, RAZOR_WIND, SKY_ATTACK, FLY, COUNTER, SUPERSONIC, THUNDER_WAVE, LEECH_SEED = 136, 13, 143, 19, 68, 48, 86, 73
SWORDS_DANCE, HARDEN, GROWL, SAND_ATTACK, AMNESIA, FOCUS_ENERGY, MINIMIZE, REFLECT = 14, 106, 45, 28, 133, 116, 107, 115
ARBOK, BEEDRILL, BUTTERFREE, PIDGEOT, PIKACHU, RAICHU, NIDOQUEEN, NIDOKING, CLEFABLE, WIGGLYTUFF = \
    24, 15, 12, 18, 25, 26, 31, 34, 36, 40
ODDISH, VILEPLUME, DIGLETT, DUGTRIO, POLIWRATH, ALAKAZAM, VICTREEBEL, GOLEM, FARFETCHD = 43, 45, 50, 51, 62, 65, 71, 76, 83
DODRIO, ELECTRODE, EXEGGUTOR = 85, 101, 103
PARALYZED, BURNED = 0x40, 0x10
SPLIT = "stat.special_split=sp_atk_sp_def"
CRITICAL = {"Battle_Random_at_Battle_CheckCriticalHit": 0}


def roll_random(value):
    """the damage roll, wherever the compiler put it"""
    return {f"Battle_Random_at_{f}": value for f in ("Battle_ApplyDamageRandomFactor", "ProcessBattleTurn",
                                                     "Port_BattleStrikeAnew", "PortRule_RandomFactor", "Battle_CalcDamage")}


def fight(a_mon, b_mon, acts_a, acts_b, rules="", **rolls):
    """turns as long as the scripted actions; the random factor is at its highest"""
    return Battle(a_mon, b_mon, acts_a, acts_b, turns=len(acts_a.split()), rules=rules, **{**SAME_DAMAGE, **rolls})


def turn_losses(side):
    """the HP a side lost in each turn (two actions)"""
    def look(s):
        ends = [e for e in s["all"][1::2]]
        before = [s["all"][0][f"{side}.rt.max_hp"]] + [e[f"{side}.rt.hp"] for e in ends]
        return tuple(x - y for x, y in zip(before, before[1:]))

    return look


def hits(side):
    """every loss of HP, one per action that took some"""
    def look(s):
        hp = [s["all"][0][f"{side}.rt.max_hp"]] + [e[f"{side}.rt.hp"] for e in s["all"]]
        return tuple(x - y for x, y in zip(hp, hp[1:]) if x > y)

    return look


def crits(over):
    """which of the hits on b were critical: they take more than this"""
    return lambda s: tuple(n > over for n in hits(1)(s))


def b_lost(s):
    return lost(s, 1)


def said(move, words):
    return lambda s: any(words in t for t in texts(action(s, move)))


def mewtwo(*moves, **fields):
    return mon(MEWTWO, *moves, **{**BIG, **fields})


def target(*moves, species=SNORLAX, **fields):
    return mon(species, *(moves or (SPLASH,)), **{**BIG, "def": 100, **fields})


# Mewtwo tackles (60 damage, a critical hit 116), with the computer out of it
def tackle(rules="", a=None, b=None, **rolls):
    return fight(mewtwo(TACKLE, **{"atk": 200, **(a or {})}), target(**(b or {})), "m0", "m0", rules, **rolls)


def three_tackles(rolls, move=TACKLE):
    return fight(mewtwo(move, atk=200), target(), "m0 m0 m0", "m0 m0 m0", Battle_Random_at_Battle_CheckCriticalHit=rolls)


def buffed(species, field, value, rules=""):
    """the stat that the Pokémon comes in with"""
    return fight(mon(species, SPLASH, **{field: value}), idle, "m0", "m0", rules)


# Mewtwo's Surf (Special 200) on a target whose party Special is 200
def surf_on(species, rules=SPLIT):
    return fight(mewtwo(SURF, spc=200), target(species=species, spc=200), "m0", "m0", rules)


def buff(name, original, buffed_key, battle, look, before, after):
    BATTLES["stat.base_stat_revisions/" + name] = (battle, look, {original: before, buffed_key: after})


BATTLES = {
    # Surf on Snorlax: Special 110, or Sp. Def 110 + 2 * (110 - 65)
    "stat.special_split": (fight(mewtwo(SURF, spc=200), target(spc=110), "m0", "m0"), b_lost,
                           {"one_special": 147, "sp_atk_sp_def": 81}),
    # Focus Energy, then three Tackles. Chances of 256: 12, 182, 96, 255
    "crit.focus_energy": (fight(mewtwo(FOCUS_ENERGY, TACKLE, atk=200, **FAST), target(), "m0 m1 m1 m1", "m0 m0 m0 m0",
                                Battle_Random_at_Battle_CheckCriticalHit="90,150,200"), crits(80),
                          {"quarters": (False, False, False), "raises": (True, True, False),
                           "one_stage_up_32_out": (True, False, False), "two_stages_up_1_in_2": (True, True, True)}),
    # 51, 65, 17 of 256 and 1 in 24
    "crit.rate_formula": (three_tackles("14,24,60"), crits(80),
                          {"speed_plus_76": (True, True, False), "half_speed": (True, True, True),
                           "fixed_stages_from_17_out": (True, False, False),
                           "fixed_stages_from_1_in_24": (False, True, False)}),
    "crit.damage_multiplier": (tackle(**CRITICAL), b_lost, {"level_doubled": 116, "damage_x2": 118, "damage_x1_5": 90}),
    # Slash: 255, 192 or 153 of 256
    "crit.high_crit_multiplier": (fight(mewtwo(SLASH, atk=200), target(), "m0 m0", "m0 m0",
                                        Battle_Random_at_Battle_CheckCriticalHit="180,200"), crits(150),
                                  {"eight_times_the_normal_rate_up": (True, True), "two_stages_up_64_out": (True, False),
                                   "one_stage_up_1_in_8": (False, False)}),
    "crit.high_crit_moves/razor_wind": (fight(mewtwo(RAZOR_WIND), target(), "m0 m0", "m0 m0",
                                              Battle_Random_at_Battle_CheckCriticalHit=100),
                                        b("unk_5B"), {"normal_rate": 0, "raised_rate": 1}),
    "crit.high_crit_moves/sky_attack": (fight(mewtwo(SKY_ATTACK), target(), "m0 m0", "m0 m0",
                                              Battle_Random_at_Battle_CheckCriticalHit=100),
                                        b("unk_5B"), {"normal_rate": 0, "raised_rate": 1}),
    # +2 Attack against +1 Defense
    "crit.stat_stages": (fight(mewtwo(SWORDS_DANCE, TACKLE, atk=100), target(HARDEN, SPLASH), "m0 m1", "m0 m1", **CRITICAL),
                         b_lost, {"all_of_them_good_and_bad": 59, "all_unless_the_attackers_stage": 78,
                                  "only_the_attackers_drops": 116}),
    # burned: a critical hit before Swords Dance and one after it
    "dmg.burn_halving/on_crits": (fight(mewtwo(TACKLE, SWORDS_DANCE, atk=200, status=BURNED), target(), "m0 m1 m0",
                                        "m0 m0 m0", **CRITICAL), hits(1),
                                  {"critical_hits_always_ignore_the_burn": (116, 116),
                                   "ignored_unless_the_attackers_stage_beats": (116, 59),
                                   "critical_hits_are_still_halved": (59, 59)}),
    "dmg.screens_ignored_by_crit": (fight(mewtwo(SWORDS_DANCE, TACKLE, atk=100), target(REFLECT, SPLASH, **FAST), "m0 m1",
                                          "m0 m1", **CRITICAL), b_lost,
                                    {"critical_hits_ignore_screens": 59, "ignored_unless_the_attackers_stage_beats": 30}),
    "dmg.burn_halving/where": (tackle(a={"status": BURNED}), b_lost,
                               {"halves_the_stored_attack_stat": 31, "halves_the_final_damage_of_physical": 30}),
    "dmg.screens_effect": (fight(mewtwo(SPLASH, TACKLE, atk=200), target(REFLECT, SPLASH, **FAST), "m0 m1", "m0 m1"), b_lost,
                           {"double_defense": 31, "halve_damage": 30}),
    "dmg.screens_duration/length": (fight(mewtwo(SPLASH, TACKLE, atk=200), target(REFLECT, SPLASH, **FAST),
                                          "m0 m1 m1 m1 m1 m1", "m0 m1 m1 m1 m1 m1"), lambda s: hits(1)(s)[-2:],
                                    {"no_turn_limit": (31, 31), "5_turns": (31, 60)}),
    # b puts up Reflect and switches
    "dmg.screens_duration/side": (fight(mewtwo(SPLASH, TACKLE, atk=200), [target(REFLECT, **FAST), target()], "m0 m1",
                                        "m0 s1"), b_lost,
                                  {"only_the_user_lost_when": 60, "the_whole_side_kept_when_switching": 31}),
    # b has Reflect at the first self-hit, both sides at the second
    "dmg.screens_affect_confusion": (
        fight(mewtwo(SPLASH, REFLECT, **{"atk": 100, "def": 100, "spd": 10}), target(REFLECT, SUPERSONIC, SPLASH, **FAST),
              "m0 m0 m1 m0", "m0 m1 m2 m2", Battle_Random_at_Battle_CheckMonCanAct="255,0,255",
              Battle_Random_at_BattleEffect_Confuse=3),
        hits(0), {"the_opponents_reflect": (18, 18), "the_users_own_reflect": (35, 18), "neither": (35, 35)}),
    "dmg.explosion_defense_halved": (fight(mewtwo(EXPLOSION, atk=200), target(), "m0", "m0"), b_lost,
                                     {"yes_defense_is_halved": 573, "no_full_defense": 287}),
    "dmg.random_range": (tackle(**roll_random(217)), b_lost,
                         {"217_255_to_255_255_39": 51, "85_to_100_16_equally_likely": 54}),
    # 61 damage, a same-type bonus, a roll of 217
    "dmg.random_position": (fight(target(TACKLE, atk=204), target(species=CHANSEY), "m0", "m0", **roll_random(217)), b_lost,
                            {"last_after_same_type_bonus": 77, "before_same_type_bonus_and_matchup": 76}),
    # Turn 2: b is fully paralyzed and Counter meets the Tackle of turn 1. Turn 3: b hurts itself
    "dmg.last_damage_shared": (
        fight(mewtwo(SUPERSONIC, COUNTER, **{"def": 100, "spd": 10}), target(TACKLE, atk=100, status=PARALYZED, **FAST),
              "m0 m1 m1", "m0 m0 m0", "dmg.last_damage_cleared_by_status_moves=few_moves",
              Battle_Random_at_Battle_CheckMonCanAct="255,0,0,255", Battle_Random_at_BattleEffect_Confuse=3),
        turn_losses(1), {"shared_kept": (0, 92, 105), "shared_cleared_each_turn": (0, 0, 105), "per_pokemon": (0, 0, 35)}),
    # Counter after a recharge turn (Hyper Beam 192), then after a turn lost to freezing (Ice Beam 81)
    "dmg.last_damage_cleared_by_status_moves": (
        fight(mewtwo(SPLASH, COUNTER, ICE_BEAM, **{"def": 100, "spc": 100, "spd": 10}),
              target(HYPER_BEAM, TACKLE, atk=100, spc=100, **FAST), "m0 m1 m2 m1", "m0 m0 m1 m1",
              Battle_Random_at_BattleEffect_SecondaryStatusChance=0),
        turn_losses(1), {"few_moves": (0, 384, 81, 162), "often": (0, 0, 81, 162),
                         "start_of_each_turn_and_every": (0, 0, 81, 0)}),
    # Hi Jump Kick misses; the crash is 1/8 of what it would have done
    "acc.miss_animation_or_damage_calc": (fight(mewtwo(HI_JUMP_KICK, atk=200), target(), "m0", "m0", Battle_RandomAccuracy=254),
                                          lambda s: lost(s, 0), {"0_always": 1, "0_except_for_jump_kick": 36}),
    # 60 into a Substitute of 25, then Counter
    "dmg.overkill_trimmed": (fight(mewtwo(SPLASH, TACKLE, atk=200), target(SUBSTITUTE, COUNTER, maxhp=100, hp=100), "m0 m1",
                                   "m0 m1"), lambda s: lost(s, 0),
                             {"hp_really_lost_but_full_damage": 120, "hp_really_lost_and_0_after": 0,
                              "hp_really_lost_also_against": 50}),
    # Explosion breaks a Substitute
    "dmg.explosion_ko_order": (fight(mewtwo(EXPLOSION, atk=200), target(SUBSTITUTE, maxhp=100, hp=100, **FAST), "m0", "m0",
                                     "explosion.on_miss=survives_breaking_substitute"), lambda s: s["0.rt.hp"] > 0,
                               {"after_the_damage": True, "before_the_damage": False}),
    "crit.multi_hit": (fight(mewtwo(DOUBLE_KICK, atk=100), target(), "m0", "m0",
                             Battle_Random_at_Battle_CheckCriticalHit="0,255"), b_lost,
                       {"once_for_the_whole_move": 204, "for_each_strike": 156}),
    "dmg.multihit_target_state": (fight(mewtwo(DOUBLE_KICK, atk=100), target(), "m0", "m0", **roll_random("255,217")), b_lost,
                                  {"once_every_strike_repeats_the_same": 108, "every_strike_is_calculated_again": 99}),
    "stat.stage_table": (fight(mewtwo(SPLASH, atk=300), target(GROWL), "m0", "m0"), a("atk"),
                         {"percent_table_25_28_33_40": 198, "exact_fractions_2_8_to_2": 200}),
    "stat.cap_999": (fight(mewtwo(SWORDS_DANCE, atk=600), idle, "m0", "m0"), a("atk"), {"capped_at_999": 999, "no_cap": 1200}),
    "stat.min_after_status_cut": (fight(mewtwo(SPLASH, spd=3, status=PARALYZED), idle, "m0", "m0"), a("spd"),
                                  {"no_at_least_1": 1, "yes_there_is_no_minimum": 0}),
    "stat.stage_at_limit_behaviour": (fight(mewtwo(SWORDS_DANCE, atk=999), idle, "m0", "m0"),
                                      lambda s: (s["0.rt.stage_atk"], said("swords", "nothing")(s)),
                                      {"refused_at_999_or_1": (8, True), "the_message_says_nothing_happened": (9, True),
                                       "refused_before_anything_changes": (7, True),
                                       "only_the_stage_limit_counts": (9, False)}),
    # Surf against evasion +2 (rolls 140 and 160) and +5 (roll 93)
    "stat.stage_table_accuracy": (
        fight(mewtwo(SPLASH, SURF, spd=10), target(DOUBLE_TEAM, SPLASH, **FAST), "m0 m0 m1 m1 m0 m0 m0 m1",
              "m0 m0 m1 m1 m0 m0 m0 m1", Battle_RandomAccuracy="140,160,93"),
        lambda s: tuple(turn_losses(1)(s)[t] > 0 for t in (2, 3, 7)),
        {"general_table": (False, False, False), "accuracy_table": (True, True, False),
         "table_33_to_300_with_60": (True, False, False), "exact_thirds_one_combined_stage": (True, False, True)}),
    # accuracy -1 against evasion +1: 143 of 255, or 168 as one stage
    "acc.formula/combination": (fight(mewtwo(SPLASH, SURF, spd=10), target(SAND_ATTACK, DOUBLE_TEAM, **FAST), "m0 m1",
                                      "m0 m1", Battle_RandomAccuracy="0,150"), lambda s: b_lost(s) > 0,
                                {"one_after_the_other": False, "one_combined_stage": True}),
    "acc.ohko_stage_interaction": (fight(mewtwo(SPLASH, HORN_DRILL, **FAST), target(DOUBLE_TEAM, SPLASH, spd=5), "m0 m1",
                                         "m0 m1", Battle_RandomAccuracy=60), lambda s: s["1.rt.hp"] == 0,
                                   {"yes_like_any_other_move": False, "no_stages_are_ignored": True}),
    "acc.thunder_wave_immune_before_roll": (
        fight(mewtwo(THUNDER_WAVE), target(species=DIGLETT, status=PARALYZED), "m0", "m0"), said("thunder wave", "failed"),
        {"existing_status_then_ground_type_then": False, "accuracy_is_rolled_first_but_ground": True,
         "ground_type_then_accuracy_then_existing": True}),
    "acc.leech_seed_order": (fight(mewtwo(LEECH_SEED), target(species=ODDISH), "m0", "m0"), said("leech seed", "failed"),
                             {"accuracy_then_grass_type_then_already": False, "accuracy_is_rolled_first": True,
                              "grass_type_then_accuracy_then_already": True}),
    # Swift at a flying target, then at a flying one behind a Substitute
    "acc.swift_always_hits/vs_fly_dig": (
        fight(mewtwo(SWIFT, SPLASH, spd=10), target(FLY, SUBSTITUTE, atk=50, **FAST), "m0 m1 m1 m0", "m0 m1 m0"),
        lambda s: (turn_losses(1)(s)[0] > 0, s["all"][-1]["1.rt.unk_59"] < max(e["1.rt.unk_59"] for e in s["all"])),
        {"yes_always": (True, True), "only_if_the_target_has": (False, True), "no_swift_misses": (False, False)}),
}

buff("alakazam", "original_sp_def_85", "buffed_sp_def_95", surf_on(ALAKAZAM), b_lost, 161, 135)
buff("exeggutor", "original_sp_def_65", "buffed_sp_def_75", surf_on(EXEGGUTOR), b_lost, 100, 80)
buff("victreebel", "original_sp_def_60", "buffed_sp_def_70", surf_on(VICTREEBEL), b_lost, 67, 58)
buff("pikachu", "original_defense_30_sp_def_40", "buffed_defense_40_sp_def_50", surf_on(PIKACHU),
     lambda s: (s["1.rt.def"], lost(s, 1)), (100, 90), (120, 81))
for name, species, original, key, field, before, after in (
        ("arbok", ARBOK, "original_attack_85", "buffed_attack_95", "atk", 200, 220),
        ("beedrill", BEEDRILL, "original_attack_80", "buffed_attack_90", "atk", 200, 220),
        ("dugtrio", DUGTRIO, "original_attack_80", "buffed_attack_100", "atk", 200, 240),
        ("farfetchd", FARFETCHD, "original_attack_65", "buffed_attack_90", "atk", 200, 250),
        ("golem", GOLEM, "original_attack_110", "buffed_attack_120", "atk", 200, 220),
        ("nidoking", NIDOKING, "original_attack_92", "buffed_attack_102", "atk", 200, 220),
        ("nidoqueen", NIDOQUEEN, "original_attack_82", "buffed_attack_92", "atk", 200, 220),
        ("poliwrath", POLIWRATH, "original_attack_85", "buffed_attack_95", "atk", 200, 220),
        ("dodrio", DODRIO, "original_speed_100", "buffed_speed_110", "spd", 200, 220),
        ("electrode", ELECTRODE, "original_speed_140", "buffed_speed_150", "spd", 200, 220),
        ("pidgeot", PIDGEOT, "original_speed_91", "buffed_speed_101", "spd", 200, 220),
        ("raichu", RAICHU, "original_speed_100", "buffed_speed_110", "spd", 200, 220)):
    buff(name, original, key, buffed(species, field, 200), a(field), before, after)
# Sp. Atk: the party's Special 200, moved to the base Sp. Atk of the battle
for name, species, original, key, before, after in (
        ("butterfree", BUTTERFREE, "original_sp_atk_80", "buffed_sp_atk_90", 200, 220),
        ("clefable", CLEFABLE, "original_sp_atk_85", "buffed_sp_atk_95", 200, 220),
        ("vileplume", VILEPLUME, "original_sp_atk_100", "buffed_sp_atk_110", 200, 220),
        ("wigglytuff", WIGGLYTUFF, "original_sp_atk_75", "buffed_sp_atk_85", 250, 270)):
    buff(name, original, key, buffed(species, "spc", 200, SPLIT), a("spc"), before, after)
