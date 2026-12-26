"""Battles for the rules about status moves and PP (tools/rule_battles.py)."""
from rule_battle_kit import *  # noqa: F403

SPLASH_, TACKLE, ACID, LEER, ROAR, WHIRLWIND, DISABLE, MIST, SUPERSONIC, FLASH = 150, 33, 51, 43, 46, 18, 50, 54, 48, 148
TOXIC_MOVE, THUNDER_WAVE, THUNDERBOLT, STRING_SHOT, RAGE, THRASH, TELEPORT, FLY, GROWTH, MINIMIZE = 92, 86, 85, 81, 99, 37, 100, 19, 74, 107
MIMIC, HAZE, REFLECT, FOCUS_ENERGY, METRONOME, MIRROR_MOVE, AGILITY, SWORDS_DANCE, TRANSFORM, CONVERSION = 102, 114, 115, 116, 118, 119, 97, 14, 144, 160
STRUGGLE, GROWL = 165, 45
ABRA = 63
POISONED, PARALYZED = 0x08, 0x40
THRASHING, CONFUSED = 0x02, 0x80
BIG = {"maxhp": 900, "hp": 900}
SLOW = {"spd": 10}
QUICK = {"spd": 900}


def chansey(*moves, **more):
    return mon(CHANSEY, *moves, **{**BIG, **more})


def lax(*moves, **more):
    return mon(SNORLAX, *moves, **{**BIG, **more})


AMNESIA = 133


def two(*moves, **more):
    return mon(MEWTWO, *moves, **{**BIG, **more})


def versus(a, b, acts_a, acts_b, turns=None, **more):
    return Battle(a, b, acts_a, acts_b, turns=turns or len(acts_a.split()), **more)


def pp(side, slot):
    return lambda s: s[f"{side}.rt.pp{slot}"] & 0x3F


def both(*looks):
    return lambda s: tuple(look(s) for look in looks)


def hurt(side):
    return lambda s: s[f"{side}.rt.hp"] < s[f"{side}.rt.max_hp"]


def times_hurt(side):
    def look(s):
        hp = [s["all"][0][f"{side}.rt.max_hp"]] + [e[f"{side}.rt.hp"] for e in s["all"]]
        return sum(later < earlier for earlier, later in zip(hp, hp[1:]))
    return look


def first_action_of(species):  # of side 1: how many actions came before it was there
    return lambda s: next((n for n, e in enumerate(s["all"]) if e["1.rt.species"] == species), None)


def disabled_move(s):
    return s["1.rt.unk_57"]


# a disables, b takes the roll's slot and count
def disable(a_moves, b, acts_a, acts_b, roll="0,7", **more):
    return versus(two(*a_moves, **QUICK), b, acts_a, acts_b, Battle_Random_at_BattleEffect_Disable=roll, **more)


# b has moved when a's Disable of four turns takes hold: is a move blocked as each of six turns begins?
def disable_of_four(rules):
    return versus(two(DISABLE, SPLASH_, **SLOW), chansey(SPLASH_, TACKLE, atk=5, **QUICK), "m0 m1 m1 m1 m1 m1",
                  "m1 m1 m1 m1 m1 m1", rules="sm.disable/duration=always_4_of_the_targets_turns " + rules,
                  Battle_Random_at_BattleEffect_Disable=0)


def blocked_at_the_start(s):
    return [int(e["1.rt.unk_52"] != 0) for e in s["turns"]]


def haze_after(move, look_side="0", **more):  # turn 1: the move, turn 2: Haze
    return versus(two(move, HAZE, **QUICK), chansey(SPLASH_, **SLOW), "m0 m1", "m0 m0", **more)


def metronome(rolls, *moves, b=None):
    return versus(two(METRONOME, *moves, **QUICK), b or lax(SPLASH_, **SLOW), "m0", "m0",
                  Battle_Random_at_Battle_Effect_Metronome=rolls)


CALLER_IS_LAST = ("sm.mimic_choice_modes=the_last_move_the_target_used "
                  "move.called_move_leaves_no_last_move=metronome_or_mirror_move_itself")


def mirror(a_moves, b_move, b_again, **more):
    return versus(two(*a_moves, **SLOW), lax(b_move, b_again, **QUICK), "m0 m0", "m0 m1", **more)


BATTLES = {
    "sm.thunder_wave_accuracy": (versus(two(THUNDER_WAVE), chansey(SPLASH_), "m0", "m0", Battle_RandomAccuracy=235),
                                 lambda s: s["1.rt.status"] != 0, {"100": True, "90": False}),
    "sm.toxic_accuracy": (versus(two(TOXIC_MOVE), chansey(SPLASH_), "m0", "m0", Battle_RandomAccuracy=220),
                          lambda s: s["1.rt.status"] != 0, {"85": False, "90": True}),
    "sm.disable/accuracy": (versus(two(DISABLE), chansey(SPLASH_, **SLOW), "m0", "m0", Battle_RandomAccuracy=200,
                                   Battle_Random_at_BattleEffect_Disable="0,7"),
                            lambda s: s["1.rt.unk_52"] != 0, {"55": False, "100": True}),
    "sm.kinesis_flash_smokescreen/flash": (versus(two(FLASH), chansey(SPLASH_), "m0", "m0", Battle_RandomAccuracy=200),
                                           b("stage_acc"), {"70": 7, "100": 6}),
    "sm.haze/target_status": (versus(two(HAZE), chansey(SPLASH_, status=POISONED), "m0", "m0"),
                              lambda s: s["1.rt.status"] != 0, {"cured": False, "kept": True}),
    "sm.minimize": (versus(two(MINIMIZE), chansey(SPLASH_), "m0", "m0"), a("stage_eva"), {"1_stage": 8, "2_stages": 9}),
    "sm.string_shot": (versus(two(STRING_SHOT), chansey(SPLASH_), "m0", "m0"), b("stage_spd"),
                       {"1_stage": 6, "2_stages": 5}),
    # with separate Sp. Def, and without
    "sm.growth_special": (versus(two(GROWTH), chansey(SPLASH_), "m0", "m0", rules="stat.special_split=sp_atk_sp_def").also(
                              versus(two(GROWTH), chansey(SPLASH_), "m0", "m0")),
                          lambda s: (s["0.rt.stage_atk"], s["0.rt.stage_spc"], s["also"][0]["0.rt.stage_atk"]),
                          {"special_by_1_stage_for_attack": (7, 8, 7), "special_attack_by_1_stage": (7, 8, 7),
                           "attack_and_special_attack_by_1": (8, 8, 7)}),
    # the attacker's stage; Sp. Def's is the byte after the evasion stage
    "sm.amnesia": (versus(two(AMNESIA), chansey(SPLASH_), "m0", "m0", rules="stat.special_split=sp_atk_sp_def"), a("stage_spc"),
                   {"special_by_2_stages_for_attack": 9, "special_defense_by_2_stages_only": 7}),
    # b flies first; Whirlwind (late, or in Stadium 1 by Speed) comes after it, twice
    "sm.roar_whirlwind": (versus(two(WHIRLWIND, **QUICK), [lax(FLY, spd=950), chansey(SPLASH_)], "m0 m0 m0",
                                 "m0 m0 m0"),
                          first_action_of(CHANSEY), {"nothing": None, "force_a_random_switch_but_only": 2,
                                                       "force_a_random_switch_and_never": 4,
                                                     "force_a_random_switch_but_can_miss": 4}),
    # both sides teleport: the player's and the computer's
    "sm.teleport": (Battle([mon(ABRA, TELEPORT, **QUICK, **BIG), chansey(SPLASH_)],
                           [mon(ABRA, TELEPORT, spd=800, **BIG), lax(SPLASH_)], "m0 m0", None, turns=2),
                    both(a("species"), b("species")),
                    {"it_fails": (ABRA, ABRA), "switches_the_user_out": (CHANSEY, SNORLAX)}),
    # b's Tackle is its last move
    "sm.disable/move_choice": (disable([DISABLE], lax(SPLASH_, TACKLE, spd=950), "m0", "m1"), disabled_move,
                               {"a_random_move_the_target_knows": SPLASH_, "the_last_move_the_target_used": TACKLE}),
    "sm.disable/duration": (disable([DISABLE], chansey(SPLASH_, TACKLE, **SLOW), "m0", "m1", roll="0,0,3",
                                    Battle_Random_at_PortRule_DisableCount=3),
                            lambda s: s["1.rt.unk_52"] & 15,
                            {"0_to_7_of_the_targets": 0, "1_to_7_of_the_targets": 3, "always_4_of_the_targets_turns": 4,
                             "2_to_5_turns": 1}),
    # a disables, then puts b to sleep
    "sm.disable_counts_blocked_turns": (disable([DISABLE, SPORE], chansey(SPLASH_, **SLOW), "m0 m1", "m0 m0",
                                                Battle_Random_at_BattleEffect_Sleep=3)
                                        .also(disable_of_four("sm.disable/move_choice=a_random_move_the_target_knows")),
                                        lambda s: (s["1.rt.unk_52"] & 15, blocked_at_the_start(s["also"][0])),
                                        {"no_for_sleep_freeze_trapping_flinching": (7, [0, 1, 1, 1, 1, 1]),
                                         "yes_it_ticks_at_the_end": (6, [0, 1, 1, 1, 1, 0])}),
    "sm.disabled_lock_softlock": (disable([SPLASH_, DISABLE], lax(THRASH, atk=20, **SLOW), "m0 m1", "m0 m0"),
                                  flag(b("unk_4C"), THRASHING),
                                  {"turns_are_lost_and_the_lock": True, "the_turn_is_lost": False}),
    "sm.disable_pp_check_side": (versus(two(DISABLE), lax(SPLASH_, TACKLE, p1=0, p2=10, **QUICK), "m0", "m1",
                                        Battle_Random_at_BattleEffect_Disable="0,1,3"),
                                 disabled_move, {"yes_on_a_com_pokemon": TACKLE, "yes_pp_is_never_checked": SPLASH_,
                                                 "no_it_fails_if_the_last": 0}),
    # the computer plays b, which has PP for Splash alone; the player asks for Growl
    "sm.mimic_choice_modes": (Battle(two(MIMIC, **SLOW), lax(SPLASH_, TACKLE, GROWL, p1=20, p2=0, p3=0, **QUICK),
                                     "m0 p2", None, BattleAnim_RandomRange_at_BattleEffect_Mimic=1),
                              a("move1"), {"the_player_picks_from_a_menu": GROWL, "random_for_everyone": TACKLE,
                                           "the_last_move_the_target_used": SPLASH_}),
    "sm.mimic_duplicate": (versus(two(MIMIC, SPLASH_), lax(SPLASH_), "m0", "m0"), a("move1"),
                           {"yes": SPLASH_, "no_it_fails": MIMIC}),
    "sm.mimic/pp": (versus(two(MIMIC, p1=10), lax(SPLASH_), "m0", "m0"), pp(0, 1),
                    {"the_pp_left_in_mimics_slot": 9, "5_pp": 5, "the_full_base_pp": 40}),
    "sm.mimic/accuracy": (versus(two(MIMIC), lax(SPLASH_), "m0", "m0", Battle_RandomAccuracy=255), a("move1"),
                          {"rolls_accuracy": MIMIC, "never_misses": SPLASH_}),
    # a mimics a Struggle, then a Metronome; by the last move, a Metronome and a Mirror Move that have called another
    "sm.mimic_copies_anything": (versus(two(MIMIC, MIMIC, **QUICK), [lax(STRUGGLE, **SLOW), lax(METRONOME, **SLOW)],
                                        "m0 m1", "m0 s1").also(
                                     versus(two(MIMIC, **SLOW), lax(METRONOME, **QUICK), "m0", "m0", rules=CALLER_IS_LAST,
                                            Battle_Random_at_Battle_Effect_Metronome=SPLASH_),
                                     versus(two(TACKLE, MIMIC, atk=50, **SLOW), lax(SPLASH_, MIRROR_MOVE, **QUICK), "m0 m1",
                                            "m0 m1", rules=CALLER_IS_LAST)),
                                 lambda s: (s["all"][2]["0.rt.move1"], s["all"][2]["0.rt.move2"],
                                            s["also"][0]["0.rt.move1"], s["also"][1]["0.rt.move2"]),
                                 {"none": (STRUGGLE, METRONOME, METRONOME, MIRROR_MOVE),
                                  "struggle": (MIMIC, METRONOME, MIMIC, MIMIC),
                                  "struggle_mimic_and_transform": (MIMIC, METRONOME, METRONOME, MIRROR_MOVE),
                                  "struggle_mimic_and_metronome": (MIMIC, MIMIC, MIMIC, MIRROR_MOVE)}),
    "sm.haze_scope/disable": (disable([DISABLE, HAZE], chansey(SPLASH_, **SLOW), "m0 m1", "m0 m0"),
                              lambda s: s["1.rt.unk_52"] != 0, {"yes_for_both_sides": False, "no": True}),
    "sm.haze_scope/focus_energy": (haze_after(FOCUS_ENERGY), flag(a("unk_4D"), 0x04),
                                   {"yes_for_both_sides": False, "no": True}),
    "sm.haze_scope/mist": (haze_after(MIST), flag(a("unk_4D"), 0x02), {"yes_for_both_sides": False, "no": True}),
    "sm.haze_scope/screens": (haze_after(REFLECT), flag(a("unk_4E"), 0x04), {"yes_for_both_sides": False, "no": True}),
    "sm.haze_scope/confusion": (haze_after(SUPERSONIC, Battle_Random_at_BattleEffect_Confuse=3),
                                flag(b("unk_4C"), CONFUSED), {"yes_for_both_sides": False, "no": True}),
    "sm.haze_scope/toxic_flag": (haze_after(TOXIC_MOVE, rules="sm.haze/target_status=kept"), flag(b("unk_4E"), TOXIC),
                                 {"yes_for_both_sides": False, "no": True}),
    "sm.haze_user_status_kept": (versus(two(HAZE, spd=200, status=PARALYZED), chansey(SPLASH_), "m0", "m0",
                                        rules="sm.haze_cures_user=no"),
                                 a("spd"), {"yes": 200, "no_the_cut_stays": 50}),
    "sm.mist/secondary_drops": (versus(two(ACID, spc=50, **SLOW), chansey(MIST, **QUICK), "m0", "m0",
                                       Battle_Random_at_BattleEffect_LowerStat=0),
                                b("stage_def"), {"no_only_moves_whose_sole_effect": 6, "yes_every_drop_caused": 7}),
    # b raises Mist and switches; a leers at the newcomer
    "sm.mist/duration": (versus(two(LEER, **SLOW), [chansey(MIST, **QUICK), lax(SPLASH_)], "m0 m0 m0 m0 m0 m0 m0",
                                "m0 s1 m0 m0 m0 m0 m0", turns=6),
                         b("stage_def"), {"the_user_until_it_leaves": 1, "the_whole_side_for_5_turns": 5}),
    # b uses Tackle, which a knows, then Agility
    "sm.mirror_move": (mirror([MIRROR_MOVE, TACKLE], TACKLE, AGILITY),
                       both(times_hurt(1), a("stage_spd")),
                       {"if_the_foe_has_no_last": (1, 9), "if_the_foe_has_no_last_move_or_the_user_knows_that_move": (0, 9),
                        "if_the_foes_last_move": (1, 7),
                        "if_nothing_has_hit_the_user": (2, 7)}),
    "sm.mirror_struggle_free": (versus(two(MIRROR_MOVE, p1=10, **SLOW), lax(SPLASH_, p1=0, **QUICK), "m0", "m0"),
                                both(pp(0, 1), a("last_move")),
                                {"yes_and_it_costs_no_pp": (10, STRUGGLE), "yes_for_1_pp_of_mirror": (9, STRUGGLE),
                                 "no_it_fails": (9, MIRROR_MOVE)}),
    # a uses Tackle, is fully paralyzed as b switches, and the newcomer copies it
    "sm.mirror_move_memory_reset/on_switch": (
        versus(two(TACKLE, atk=50, status=PARALYZED, **SLOW), [lax(SPLASH_), chansey(MIRROR_MOVE, **QUICK)],
               "m0 m0 m0", "m0 s1 m0", Battle_Random_at_Battle_CheckMonCanAct="255,0,255"),
        lambda s: s["all"][3]["0.rt.hp"] < s["0.rt.max_hp"],
        {"yes_both_sides_last_moves_are": False, "no_only_a_pokemon_that_leaves": True}),
    # a uses Tackle, sleeps through the next turns, and b copies it
    "sm.mirror_move_memory_reset/on_sleep_freeze": (
        versus(two(TACKLE, atk=50, **SLOW), lax(SPLASH_, SPORE, MIRROR_MOVE, **QUICK), "m0 m0 m0", "m0 m1 m2",
               Battle_Random_at_BattleEffect_Sleep=5),
        hurt(0), {"yes": False, "no": True}),
    # Mimic, Mirror Move, Splash
    "sm.metronome/excluded_moves": (metronome("102,119,150", b=lax(TACKLE, spd=950)), a("last_move"),
                                    {"only_metronome_itself_and_struggle": MIMIC,
                                     "metronome_struggle_mimic_and_counter": TACKLE,
                                     "metronome_struggle_mimic_counter_mirror_move": SPLASH_}),
    "sm.metronome/own_moves": (metronome("14,150", SWORDS_DANCE), a("last_move"), {"yes": SWORDS_DANCE, "no": SPLASH_}),
    "sm.metronome/cut_moves": (metronome("99,150"), a("last_move"),
                               {"yes_every_old_move_stays": RAGE, "no_30_of_the_old_moves": SPLASH_}),
    # a paralyzed b: 160 Speed, cut to 40
    "sm.transform/stat_cuts": (versus(mon(DITTO, TRANSFORM, **SLOW, **BIG), lax(SPLASH_, spd=160, status=PARALYZED),
                                      "m0", "m0"),
                               a("spd"), {"yes": 40, "no": 160}),
    "sm.transform/dvs": (versus(mon(DITTO, TRANSFORM, dv=0x1111, **SLOW, **BIG), lax(SPLASH_, dv=0x7777), "m0", "m0"),
                         a("unk_24"), {"yes": 0x7777, "no": 0x1111}),
    "sm.transform/focus_energy": (versus(mon(DITTO, TRANSFORM, **SLOW, **BIG), lax(FOCUS_ENERGY, **QUICK), "m0", "m0"),
                                  flag(a("unk_4D"), 0x04), {"no": False, "yes": True}),
    # Tackle is disabled in the user's first slot; the target has it in its second: (the blocked slot, the move)
    "sm.transform/disable": (versus(mon(DITTO, TACKLE, TRANSFORM, **SLOW, **BIG), lax(DISABLE, TACKLE, **QUICK), "m1", "m0",
                                    Battle_Random_at_BattleEffect_Disable="0,7"),
                             lambda s: (s["0.rt.unk_52"] and s["0.rt.unk_52"] >> 4, s["0.rt.unk_57"]),
                             {"its_slot_stays_blocked": (0, TACKLE), "disable_ends": (0, 0), "only_the_same_move": (1, TACKLE)}),
    # Turn 1: Chansey transforms first, and the user copies a transformed target. Then two untransformed Pokémon come in.
    "sm.transform_twice": (versus(mon(DITTO, TRANSFORM, spd=10, **BIG),
                                  [chansey(TRANSFORM, spd=950), lax(SPLASH_, TRANSFORM, spd=10),
                                   lax(SWORDS_DANCE, TRANSFORM, spd=10)],
                                  "m0 m0 m1", "m0 s1 s2", turns=2, rules="sm.transform_ditto_block=allowed"),
                           lambda s: (s["all"][1]["0.rt.pp1"], s["all"][3]["0.rt.move1"]),
                           {"both_are_allowed": (5, SWORDS_DANCE), "a_transformed_target_fails_the_user": (9, SWORDS_DANCE),
                            "it_fails_if_either_side": (9, SPLASH_)}),
    # Gengar is Ghost and Poison (8, 3); Mewtwo knows an Electric (23) and a Normal (0) move
    "sm.conversion": (versus(two(THUNDERBOLT, CONVERSION), mon(GENGAR, SPLASH_), "m1", "m0",
                             Battle_Random_at_PortRule_Converted=1),
                      both(a("type1"), a("type2")),
                      {"both_types_of_the_target": (8, 3), "the_type_of_a_random_move": (0, 0),
                       "the_type_of_the_move": (23, 23)}),
    "pp.ai_pp": (Battle(two(SPLASH_), lax(SPLASH_, p1=10), "m0", None), pp(1, 1),
                 {"no_its_pp_never_runs_out": 10, "yes_like_the_player": 9}),
    # Growl with three PP Ups: 40 + 3 * 7, or 63
    "pp.pp_up": (versus(two(GROWL, p1=253), chansey(SPLASH_), "m0", "m0"), pp(0, 1),
                 {"one_fifth_of_base_pp": 60, "one_fifth_of_base_pp_no_limit_40_becomes_64": 62}),
    "pp.pp_up_level": (versus(two(GROWL, p1=40), chansey(SPLASH_), "m0", "m0"), pp(0, 1),
                       {"whatever_each_pokemon_has_0": 39, "always_3": 60}),
    "pp.locked_move_pp/rage": (versus(two(RAGE, p1=10, atk=20), chansey(SPLASH_), "m0 m0", "m0 m0"), pp(0, 1),
                               {"1_pp_for_the_whole_rage": 9, "1_pp_every_turn": 8}),
    "pp.locked_move_pp/two_turn": (versus(two(FLY, p1=10, atk=20), chansey(SPLASH_), "m0 m0", "m0 m0", turns=1),
                                   lambda s: s["all"][0]["0.rt.pp1"] & 0x3F,
                                   {"on_the_attack_turn": 10, "on_the_charge_turn": 9}),
    # Rage with its last PP, charged every turn
    "pp.underflow": (versus(two(RAGE, p1=1, atk=20), chansey(SPLASH_), "m0 m0", "m0 m0",
                            rules="pp.locked_move_pp/rage=1_pp_every_turn"),
                     pp(0, 1), {"yes_0_pp_becomes_63_pp": 63, "no_pp_never_goes_below_0": 0}),
    "pp.zero_check_missing": (versus(two(RAGE, p1=1, atk=20), chansey(SPLASH_), "m0 m0", "m0 m0",
                                     rules="pp.locked_move_pp/rage=1_pp_every_turn"),
                              both(a("last_move"), times_hurt(1)),
                              {"the_move_is_used_anyway": (RAGE, 2), "struggle_is_used_instead": (STRUGGLE, 2),
                               "the_move_fails_for_lack": (RAGE, 1)}),
}
