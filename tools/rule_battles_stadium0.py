"""Battles for the rules that Stadium 0 brought in (tools/rule_battles.py)."""
from rule_battle_kit import *  # noqa: F403

ICE_BEAM, WRAP, METRONOME, MIRROR_MOVE, COUNTER, BIDE, DOUBLE_KICK, THRASH, HAZE = 58, 35, 118, 119, 68, 117, 24, 37, 114
NIDOKING = 34
NORMAL, FLYING, POISON, GROUND, GHOST = 0, 2, 3, 4, 8  # types
TRAPPING, CHARGING, SUBSTITUTE_UP, CONFUSED, FREEZE = 0x20, 0x10, 0x10, 0x80, 0x20
# (the compiler may put Battle_ApplyDamageRandomFactor into its caller)
SAME_DAMAGE = {"Battle_Random_at_Battle_ApplyDamageRandomFactor": 255, "Battle_Random_at_ProcessBattleTurn": 255}
BIG = {"maxhp": 900, "hp": 900}


def lost(s, side):
    return s[f"{side}.rt.max_hp"] - s[f"{side}.rt.hp"]


# The computer plays b, and switches on the first turn that it is held (two rolls per decision: 254 stays, 0 leaves).
# A scripted side can't show this: like a player's, it has "no move" in its usedMove while its menu is up.
def held(a, acts_a, rules="", turns=2):
    return Battle(a, [mon(CHANSEY, SPLASH, maxhp=600, hp=600), mon(SNORLAX, SPLASH, maxhp=600, hp=600)], acts_a, None,
                  turns=turns, rules="trap.can_switch=both_may_switch " + rules, Battle_Random_at_BattleEffect_Trap=0,
                  BattleAI_RandomBelowInclusive_at_BattleAI_ChooseAction="254,254,0,0" + ",254" * 40)


# a's Mewtwo puts b to sleep after b began its move; the fast Chansey comes in and uses Haze before b acts
def haze(move, acts_a="m0 s1 m0 m1 m1 m1", turns=6):
    return Battle([mon(MEWTWO, SPORE, SPLASH, spd=10, **BIG), mon(CHANSEY, HAZE, SPLASH, spd=900, **BIG)],
                  mon(SNORLAX, move, SPLASH, spd=300, atk=80, spc=80, **BIG), acts_a, "m0 m0 m0 m1 m1 m1", turns=turns,
                  Battle_Random_at_BattleEffect_Sleep=7, **SAME_DAMAGE)


def quarter(s):
    came_in = s["0.rt.species"] == SNORLAX and s["0.rt.hp"] > 0 and b_hurt(s)
    return "the next one fights" if came_in else (s["0.rt.species"], s["0.rt.hp"], b_hurt(s))


def effectiveness(s):
    shown = " ".join(texts(action(s, "low kick")))
    return "super" if "super effective" in shown else "weak" if "not very effective" in shown else "nothing"


def immunity(s):
    return tuple("no effect" if "no effect" in shown else "missed" if "miss" in shown else shown
                 for shown in (" ".join(texts(action(s, move))) for move in ("low kick", "thunderbolt")))


def names_called_move(s):
    return any(" used " in t and "metronome" not in t for t in texts(action(s, "attacked itself")))


def counters_text(s):
    e = action(s, "counter")
    return any("critical" in t for t in texts(e)), lost(e, 0) == 2 * lost(e, 1) > 0


def rampage_text(s):  # on its last attack, after which it is confused
    e = next(e for e in s["all"] if e["0.rt.unk_4C"] & CONFUSED)
    return any("confus" in t for t in texts(e))


def com(b, a=mon(SNORLAX, SPLASH, SLASH, maxhp=900, hp=900), acts_a="m0 m0", turns=1, **more):
    return Battle(a, b, acts_a, None, turns=turns, **more)


# the engine's own computer opponent never makes its roll to switch
STAYS = {"BattleAI_RandomBelowInclusive_at_BattleAI_ChooseAction": 254}


def first_choice(s):
    e = s["all"][0]
    return e["1.rt.species"], e["1.rt.used_move"]


BATTLES = {
    "sub.blocks_secondary": (Battle(mon(MEWTWO, 60, spc=100), behind_doll, "m0", "m0",
                                    Battle_Random_at_BattleEffect_ConfuseChance=0),
                             flag(b("unk_4C"), CONFUSED), {"all_except_the_chance_to_confuse": True,
                                                           "all_side_effects_on_the_target": False}),
    # exactly a quarter left; the next Pokémon takes over and attacks on turn 2
    "sub.hp_25_percent_faint": (Battle([mon(CHANSEY, SUBSTITUTE, SPLASH, maxhp=400, hp=100, **FAST),
                                        mon(SNORLAX, SPLASH, SLASH)], mon(MEWTWO, SPLASH, maxhp=600, hp=600),
                                       "m0 m1", "m0 m0", turns=2),
                                quarter, {"yes_and_the_user_drops": "the next one fights",
                                          "no_the_move_fails": (CHANSEY, 100, False)}),
    # turn 1: Wrap on a Substitute that lasts; turn 3: a new Wrap whose first hit breaks it.
    # (holding at the end, b's evasion: 8 if it could use Double Team on turn 2, Substitute up)
    "sub.trapping": (Battle(mon(SNORLAX, WRAP, atk=210),
                            mon(CHANSEY, SUBSTITUTE, DOUBLE_TEAM, SPLASH, maxhp=400, hp=400, **FAST, **{"def": 100}),
                            "m0 m0 m0", "m0 m1 m2", turns=3, Battle_Random_at_BattleEffect_Trap=0, **SAME_DAMAGE),
                     lambda s: (bool(s["0.rt.unk_4C"] & TRAPPING), s["1.rt.stage_eva"],
                                bool(s["1.rt.unk_4D"] & SUBSTITUTE_UP)),
                     {"yes_always_even_after_the_substitute": (True, 7, False),
                      "yes_unless_the_first_hit_breaks": (False, 7, False), "never": (False, 8, False)}),
    # Hyper Beam, then a Wrap that misses; the next turn's Wrap hits; a new one two turns later. (b owes, its PP)
    "trap.recharge_clear_needs_hit": (Battle(mon(SNORLAX, WRAP, atk=20, **BIG),
                                             mon(CHANSEY, HYPER_BEAM, atk=30, p1=5, **BIG, **FAST),
                                             "m0 m0 m0 m0", "m0 m0 m0 m0", turns=4, Battle_Random_at_BattleEffect_Trap=0,
                                             Battle_RandomAccuracy="0,255,255" + ",0" * 12),
                                      lambda s: (b_owes_recharge(s), s["1.rt.pp1"]),
                                      {"yes_even_if_the_trapping_move": (False, 2),
                                       "yes_but_only_if_it_hits": (False, 3), "no_never": (True, 3)}),
    # (the newcomer was hurt, Wrap's PP)
    "trap.on_target_switch": (held(mon(SNORLAX, WRAP, SPLASH, atk=60, **FAST), "m0 m0 m1"),
                              lambda s: (b_hurt(s), s["0.rt.pp1"]),
                              {"it_loses_its_action_repeats_if": (True, 18), "it_always_loses_its_action": (False, 19)}),
    # Wrap's last PP is gone, and Splash is highlighted when it starts anew
    "trap.pp_slot_after_menu": (held(mon(SNORLAX, WRAP, SPLASH, p1=1, p2=40, atk=60, **FAST), "m0 m1 m1",
                                     "trap.on_target_switch=it_loses_its_action_repeats_if"),
                                lambda s: (s["0.rt.pp1"], s["0.rt.pp2"]),
                                {"the_trapping_moves_own_slot": (255, 40), "the_slot_highlighted_in_the_menu": (0, 39)}),
    # no usable move left: the byte behind the four PP (Snorlax's base HP, 160)
    "trap.pp_slot_4_write": (held(mon(SNORLAX, WRAP, p1=1, atk=60, **FAST), "m0 m0 m0",
                                  "trap.on_target_switch=it_loses_its_action_repeats_if "
                                  "trap.pp_slot_after_menu=the_slot_highlighted_in_the_menu"),
                             lambda s: (s["0.rt.pp1"], s["0.rt.unk_36"]),
                             {"no": (0, 160), "yes_a_fifth_slot_can_be": (0, 159)}),
    # a lost two strikes
    "multi.counter": (Battle(mon(SNORLAX, COUNTER, **BIG), mon(SNORLAX, DOUBLE_KICK, SPLASH, **BIG, **FAST), "m0", "m0",
                             **SAME_DAMAGE),
                      lambda s: lost(s, 1) / lost(s, 0),
                      {"twice_the_last_strike_only": 1, "twice_the_total_of_all_strikes": 2}),
    # what b lost for what a took on the two storing turns; then a slower b, which has chosen Splash by the time a stores
    "bide.damage_accounting/multi_hit": (Battle(mon(SNORLAX, BIDE, **BIG), mon(SNORLAX, DOUBLE_KICK, **BIG, **FAST),
                                                "m0 m0 m0", "m0 m0 m0", turns=3, Battle_Random_at_BattleEffect_Bide=0,
                                                **SAME_DAMAGE).also(
                                             Battle(mon(SNORLAX, BIDE, **BIG, **FAST), mon(SNORLAX, DOUBLE_KICK, SPLASH, **BIG),
                                                    "m0 m0 m0", "m0 m1 m1", turns=3, Battle_Random_at_BattleEffect_Bide=0,
                                                    rules="bide.damage_accounting/no_new_damage=nothing", **SAME_DAMAGE)),
                                         lambda s: (lost(s, 1) / (s["all"][0]["0.rt.hp"] - s["0.rt.hp"]),
                                                    lost(s["also"][0], 1) / lost(s["also"][0], 0)),
                                         {"only_the_last_strike": (1, 1), "all_strikes": (2, 2)}),
    # the drain is 50, and b has 3 HP left
    "seed.drain_from_low_hp": (Battle(mon(MEWTWO, 73, SPLASH, maxhp=400, hp=100, **FAST),
                                      [mon(CHANSEY, SPLASH, maxhp=800, hp=3), idle], "m0 m1", "m0 s1", turns=2),
                               lambda s: max(e["0.rt.hp"] for e in s["all"]),
                               {"heals_the_full_nominal_amount": 150, "heals_nothing": 100,
                                "heals_only_the_hp_really_lost": 103}),
    # Slash, then Solar Beam's charge turn, and Mirror Move after it. (b was hurt, a is charging)
    "charge.sets_last_move": (Battle(mon(MEWTWO, SPLASH, MIRROR_MOVE, **BIG), mon(SNORLAX, SLASH, 76, **BIG, **FAST),
                                     "m0 m1", "m0 m1", turns=2),
                              lambda s: (b_hurt(s), bool(s["0.rt.unk_4C"] & CHARGING)),
                              {"no_only_the_release_turn_counts": (True, False),
                               "yes_from_the_charge_turn_on": (False, True)}),
    # (the Haze user was hit, b is still charging)
    "sm.haze_lost_turn_charging": (haze(76), lambda s: (a("hp")(s) < 900, bool(s["1.rt.unk_4C"] & CHARGING)),
                                   {"yes": (False, True), "no_it_releases_the_move": (True, False)}),
    # Mewtwo comes back, and is hit if the Thrash goes on
    "sm.haze_locked_softlock": (haze(THRASH, "m0 s1 m0 s0 m1 m1", turns=7),
                                lambda s: s["0.rt.hp"] < min(e["0.rt.hp"] for e in s["all"][:1]),
                                {"it_never_acts_again_until": False, "it_acts_again_once_the_opponent": True}),
    # Slash was the last move on b's side; the frozen newcomer has Seismic Toss highlighted when Flamethrower thaws it
    "frz.defrost_uses_stale_move": (Battle(mon(MEWTWO, SPLASH, 53, spc=100, **BIG, **FAST),
                                           [mon(SNORLAX, SLASH, **BIG), mon(CHANSEY, 33, 69, status=FREEZE, **BIG)],
                                           "m0 m0 m1", "m0 s1 m1", turns=3),
                                    lambda s: next(e["1.rt.last_move"] for e in s["all"]
                                                   if e["1.rt.species"] == CHANSEY and e["1.rt.last_move"]),
                                    {"the_move_stored_before_it_froze": SLASH, "the_move_in_the_slot_highlighted": 69}),
    # Chansey is frozen and knocked out; then Snorlax is hit by the same Ice Beam
    "frz.clause_fainted_member": (Battle(mon(MEWTWO, ICE_BEAM, SLASH, atk=900),
                                         [mon(CHANSEY, SPLASH, maxhp=700, hp=250), mon(SNORLAX, SPLASH)],
                                         "m0 m1 m0", "m0 m0 s1 m0", turns=3,
                                         Battle_Random_at_BattleEffect_SecondaryStatusChance=0),
                                  lambda s: (s["1.rt.species"], bool(s["1.rt.status"] & FREEZE)),
                                  {"a_fainted_frozen_pokemon_still_counts": (SNORLAX, False),
                                   "only_living_pokemon_count": (SNORLAX, True)}),
    # Ditto uses up the five PP of the only move it copied: Struggle or not
    "pp.transform/blank_slots": (Battle(mon(DITTO, 144, 33, 33, 33, p2=20, p3=20, p4=20, **FAST), mon(CHANSEY, SPLASH),
                                        "m0 " * 7, "m0 " * 7, turns=7),
                                 b_hurt, {"old_pp_stays_and_can_block": False, "empty_slots_have_no_pp": True}),
    # Transform costs 1 of 10 PP; the copied Metronome gives one back or not
    "sm.transform_restores_pp": (Battle([mon(DITTO, 144, **FAST), idle], mon(CHANSEY, METRONOME, SPLASH), "m0 m0 s1 s0",
                                        "m1 m1 m1 m1", turns=2, Battle_Random_at_Battle_Effect_Metronome=SPLASH),
                                 a("pp1"), {"yes_1_pp_per_called_move": 10, "no": 9}),
    "acc.swift_always_hits/vs_fly_dig": (Battle(mon(MEWTWO, 129), mon(CHANSEY, 19, **FAST), "m0", "m0"),
                                         b_hurt, {"yes_always": True, "only_if_the_target_has": False}),
    # Fighting against Normal/Poison: twice, then half
    "type.effectiveness_message": (Battle(mon(MEWTWO, 67), mon(CHANSEY, SPLASH, type1=NORMAL, type2=POISON, **BIG),
                                          "m0", "m0"),
                                   effectiveness, {"only_the_last_matching_chart_row": "weak",
                                                   "the_combined_result_of_both_types": "nothing"}),
    # Low Kick into Normal/Ghost, whose immunity is the chart's last matching row; Thunderbolt into Ground/Flying, where
    # it is the first
    "type.immune_text_dual": (Battle(mon(MEWTWO, 67, 85, **FAST),
                                     [mon(CHANSEY, SPLASH, type1=NORMAL, type2=GHOST, **BIG),
                                      mon(SNORLAX, SPLASH, type1=GROUND, type2=FLYING, **BIG)], "m0 m1", "m0 s1", turns=2),
                              immunity, {"doesnt_affect_only_if_the_immunity": ("no effect", "missed"),
                                         "always_attack_missed": ("missed", "missed"),
                                         "always_doesnt_affect": ("no effect", "no effect")}),
    # Counter's own critical roll comes up. (it says so, the damage is doubled once)
    "crit.stale_flag_on_counter": (Battle(mon(CHANSEY, 33, atk=100, **BIG, **FAST), mon(SNORLAX, COUNTER, **BIG), "m0", "m0",
                                          Battle_Random_at_Battle_CheckCriticalHit="255,0"),
                                   counters_text, {"yes": (True, True), "no": (False, True)}),
    "ui.jp_mirror_move_buffer": (Battle(mon(MEWTWO, MIRROR_MOVE, **FAST), idle, "m0", "m0"),
                                 lambda s: "mirror move" in text(action(s, "failed"), 13),
                                 {"removed": False, "not_removed": True}),
    "rampage.confusion/message": (Battle(mon(SNORLAX, THRASH, atk=50), mon(CHANSEY, SPLASH, **BIG), "m0 " * 4, "m0 " * 4,
                                         turns=4),
                                  rampage_text, {"no_message": False, "a_message_is_shown": True}),
    # Confuse Ray, then the Metronome user hits itself
    "ui.metronome_confusion_name": (Battle(mon(SNORLAX, METRONOME, atk=50), mon(CHANSEY, 109, **FAST), "m0", "m0"),
                                    names_called_move, {"no_move_is_named": False, "a_random_move_is_named": True}),

    # ---- the computer opponent (b): the first thing that it does ----
    # A healthy target: Toxic comes before any attack that doesn't win at once
    "ai.move_choice": (com([mon(MEWTWO, 94, 92, 86)]),
                       first_choice, {"a_fixed_list_of_priorities": (MEWTWO, 92), "score_from_an_exchange_of_damage": (MEWTWO, 94)}),
    # frozen: Gengar is fast and has Explosion, so it meets most demands
    "ai.switch": (com([mon(MEWTWO, 33, status=FREEZE), mon(CHANSEY, 33), mon(GENGAR, 33, 153)], **STAYS),
                  lambda s: s["1.rt.species"], {"when_frozen_badly_poisoned_asleep": GENGAR,
                                                "by_a_probability_from_comparing_match": MEWTWO}),
    # Snorlax does more damage than the others; but nobody meets all the demands, and of those who meet the rest the last
    # one comes in
    "rule.trainer_sendout_order": (com([mon(CATERPIE, SPLASH, maxhp=20, hp=1), mon(CHANSEY, SPLASH), mon(SNORLAX, 34, 63),
                                        mon(GENGAR, SPLASH)], mon(MEWTWO, 34, **BIG, **FAST), "m0 m0", turns=2,
                                       **STAYS),
                                   lambda s: s["1.rt.species"], {"the_best_match_up_relaxing": GENGAR,
                                                                 "best_match_up_or_a_random": SNORLAX}),
    # Super Fang against 900 HP, by a user with 100
    "ai.super_fang_estimate": (com([mon(MEWTWO, SLASH, 162, maxhp=400, hp=100)]),
                               first_choice, {"the_targets_hp": (MEWTWO, 162), "its_own_hp_bug": (MEWTWO, SLASH)}),
    # Electrode ought to be faster, but this one is not: once that is known, Mewtwo dares to use Recover
    "ai.remembers_speed_order": (com([mon(MEWTWO, 94, 105, spd=200, maxhp=400, hp=100)], mon(101, SPLASH, spd=5, **BIG),
                                     turns=2, rules="ai.move_choice=a_fixed_list_of_priorities"),
                                 b("used_move"), {"no": 94, "yes": 105}),
    # a critical hit for more than half of Mewtwo's HP: too much to heal, or half as much
    "crit.received_crit_ai": (com([mon(MEWTWO, 33, 105, spd=200, maxhp=400, hp=400, **{"def": 100})],
                                  mon(SNORLAX, SLASH, SPLASH, spd=5, atk=168, **BIG), "m0 m1", turns=2,
                                  rules="ai.move_choice=a_fixed_list_of_priorities",
                                  Battle_Random_at_Battle_CheckCriticalHit="255,0", **SAME_DAMAGE),
                              b("used_move"), {"yes_remembered_at_half": 105, "no_critical_hits_are_not_discounted": 33}),
    # Earthquake for Magneton, or Ice Beam for the Dragonite that would come in
    "ai.predicts_switch": (com([mon(NIDOKING, 89, ICE_BEAM)], [mon(82, SPLASH, maxhp=300, hp=250), mon(149, 89, 57, **BIG)],
                               BattleAI_RandomBelowInclusive_at_BattleAI_ChooseAction=0),
                           first_choice, {"no_it_judges_the_pokemon": (NIDOKING, 89),
                                          "yes_for_trainers_whose_profile_allows": (NIDOKING, ICE_BEAM)}),
}
