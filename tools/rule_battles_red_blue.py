"""Battles for the rules that Red and Blue brought in (tools/rule_battles.py)."""
from rule_battle_kit import *  # noqa: F403
from rule_battles_stadium0 import BIG, CONFUSED, SAME_DAMAGE, lost

ABRA, TACKLE, LEER, GROWL, SWORDS_DANCE, AGILITY, SAND_ATTACK, AMNESIA = 63, 33, 43, 45, 14, 97, 28, 133
RECOVER, DISABLE, TRANSFORM, PSYWAVE, FLY, BIDE, RAGE, HI_JUMP_KICK, ABSORB = 105, 50, 144, 149, 19, 117, 99, 136, 71
SUPERSONIC, THUNDER_WAVE, TOXIC_MOVE, ICE_BEAM, HEADBUTT, DREAM_EATER, SWIFT, REFLECT = 48, 86, 92, 58, 29, 138, 129, 115
PARALYZED, BURNED, FROZEN, IN_THE_AIR = 0x40, 0x10, 0x20, 0x40
ALWAYS = {"Battle_Random_at_BattleEffect_SecondaryStatusChance": 0}
CRITICAL = {"Battle_Random_at_Battle_CheckCriticalHit": 0, **SAME_DAMAGE}
BIDES = {"Battle_Random_at_BattleEffect_Bide": 0}


def against_com(a, b, acts_a="m0", **more):
    """the computer plays b"""
    return Battle(a, b, acts_a, None, **more)


def speeds(s):
    return s["0.rt.spd"], s["1.rt.spd"]


def attacks(s):
    return s["0.rt.atk"], s["1.rt.atk"]


# Mewtwo hits, with a critical hit unless told otherwise
def hit(a, b, **more):
    return Battle(mon(MEWTWO, TACKLE, **a), mon(SNORLAX, SPLASH, **{**BIG, **b}), "m0", "m0", **{**CRITICAL, **more})


NOT_CRITICAL = {"Battle_Random_at_Battle_CheckCriticalHit": 255}
b_lost = lambda s: lost(s, 1)  # noqa: E731



def effect(side):  # of the move that is loaded
    return lambda s: int(s[f"{side}.rt.moveCache"][:2], 16)


def times_hurt(s):
    hp = [e["1.rt.hp"] for e in s["all"]]
    return sum(later < earlier for earlier, later in zip([s["1.rt.max_hp"]] + hp, hp))


def recharges_owed(s):  # after the first turn and at the end
    return bool(s["all"][1]["1.rt.unk_4D"] & RECHARGE), b_owes_recharge(s)


# Turn 1: b confuses a, which still makes its Substitute. Turn 2: b makes one, a hurts itself
def self_hit(**a):
    return Battle(mon(SNORLAX, SUBSTITUTE, spd=10, **{"atk": 100, "def": 100, **BIG, **a}),
                  mon(CHANSEY, SUPERSONIC, SUBSTITUTE, **FAST, **BIG), "m0 m0", "m0 m1", turns=2,
                  Battle_Random_at_Battle_CheckMonCanAct="0,255", Battle_Random_at_BattleEffect_Confuse=3)


def dolls(s):  # (what a's Substitute, b's Substitute and a have lost)
    return 225 - s["0.rt.unk_59"], 225 - s["1.rt.unk_59"], 675 - s["0.rt.hp"]


BATTLES = {
    # Both sides are paralyzed. Agility leaves its user without the cut and repeats the other's
    "stat.stage_recalc_reapplies_status/paralysis": (
        Battle(mon(MEWTWO, AGILITY, spd=200, status=PARALYZED), mon(SNORLAX, SPLASH, spd=160, status=PARALYZED), "m0", "m0"),
        speeds, {"agility_removes_it_stat_moves": (400, 10), "any_change_repeats": (100, 40), "one_cut": (100, 40),
                 "any_change_of_speed_removes_it": (400, 40)}),
    "stat.stage_recalc_reapplies_status/burn": (
        Battle(mon(MEWTWO, SWORDS_DANCE, atk=200, status=BURNED), mon(SNORLAX, SPLASH, atk=160, status=BURNED), "m0", "m0"),
        attacks, {"swords_dance_removes_it_stat_moves": (400, 40), "any_change_repeats": (200, 80), "one_cut": (200, 80),
                  "any_change_of_attack_removes_it": (400, 80)}),
    "stat.accuracy_drop_recuts_status": (
        Battle(mon(MEWTWO, DOUBLE_TEAM, spd=200, status=PARALYZED), mon(SNORLAX, SPLASH, spd=160, status=PARALYZED), "m0", "m0"),
        speeds, {"yes_to_the_pokemon_whose_turn": (50, 10), "changed_pokemon": (12, 40), "no": (50, 40)}),
    "rage.stat_raise_side_effects": (
        Battle(mon(SNORLAX, RAGE, atk=200, status=BURNED, **FAST, **BIG), mon(SNORLAX, TACKLE, atk=160, status=BURNED, **BIG),
               "m0", "m0", rules="stat.stage_recalc_reapplies_status/burn=swords_dance_removes_it_stat_moves"),
        attacks, {"badge_boosts_and_the_attackers_status": (300, 40), "the_raging_pokemons_own_cuts": (300, 80)}),
    "stat.badge_boosts": (against_com(mon(MEWTWO, SPLASH, atk=200), mon(SNORLAX, SPLASH, atk=160)),
                          attacks, {"yes_1_8_per_badge": (225, 160), "no_badge_boosts": (200, 160)}),
    "stat.ai_switchin_no_status_cut": (against_com(mon(MEWTWO, SPLASH, atk=200, status=BURNED),
                                                   mon(SNORLAX, SPLASH, atk=160, status=BURNED)),
                                       attacks, {"com_pokemon_enter_at_full_speed": (100, 160), "both_sides_are_cut_on_entry": (100, 80)}),
    "stat.stage_at_limit_behaviour": (Battle(mon(MEWTWO, SWORDS_DANCE, atk=999), idle, "m0", "m0"), a("stage_atk"),
                                      {"refused_at_999_or_1": 8, "the_message_says_nothing_happened": 9,
                                       "refused_before_anything_changes": 7}),
    "sm.leer_growl_accuracy_npc": (against_com(mon(MEWTWO, SPLASH), mon(SNORLAX, LEER),
                                               Battle_Random_at_PortRule_ComStatDropFails=63),
                                   a("stage_def"), {"yes_for_the_com_and_wild": 7, "no_both_sides_follow_the_same": 6}),
    "frz.clause": (Battle(mon(MEWTWO, ICE_BEAM), [mon(SNORLAX, SPLASH, **BIG), mon(CHANSEY, SPLASH, status=FROZEN)], "m0", "m0",
                          **ALWAYS), b("status"), {"off": FROZEN, "on": 0}),
    "frz.player_enemy_recharge_asymmetry": (Battle(mon(MEWTWO, ICE_BEAM, **BIG), mon(SNORLAX, HYPER_BEAM, atk=50, **FAST, **BIG),
                                                   "m0", "m0", **ALWAYS),
                                            lambda s: (s["1.rt.status"], b_owes_recharge(s)),
                                            {"cancelled_for_the_com_kept": (FROZEN, True), "cancelled_for_both_sides": (FROZEN, False)}),
    # Turn 1: Hyper Beam, then a Headbutt without a flinch. Turn 3: with one
    "fln.clears_recharge": (Battle(mon(MEWTWO, HEADBUTT, SPLASH, atk=50, **BIG), mon(SNORLAX, HYPER_BEAM, atk=50, **FAST, **BIG),
                                   "m0 m1 m0", "m0 m0 m0", turns=3, Battle_Random_at_BattleEffect_Flinch="255,0"),
                            recharges_owed, {"every_hit": (False, False), "in_link_battles_every_hit_otherwise": (False, False),
                                             "only_a_successful_flinch_cancels_it": (True, False), "never": (True, True)}),
    "bide.zeroes_both_effects": (Battle(mon(SNORLAX, BIDE, **BIG), mon(CHANSEY, HEADBUTT, **FAST), "m0", "m0"), effect(1),
                                 {"yes_the_effect_of_both_sides": 0, "no_only_the_users_own_move": 0x25}),
    "sm.disable_pp_check_side": (Battle(mon(MEWTWO, DISABLE), mon(SNORLAX, SPLASH, TACKLE, p1=0, p2=10, **FAST), "m0", "m1",
                                        Battle_Random_at_BattleEffect_Disable="0,1,3"),
                                 b("unk_57"), {"yes_on_a_com_pokemon": TACKLE, "yes_pp_is_never_checked": SPLASH}),
    "sm.transform_slot_reset": (Battle(mon(DITTO, SPLASH, TRANSFORM), mon(SNORLAX, SPLASH, TACKLE, **FAST), "m1", "m0"),
                                lambda s: s["0.unk_0C"], {"the_first_slot": 0, "the_slot_that_was_used": 1}),
    # b is in the air
    "sm.transform_invulnerable_bug": (Battle(mon(DITTO, TRANSFORM), mon(SNORLAX, FLY, **FAST), "m0", "m0"),
                                      flag(a("unk_4E"), TRANSFORMED), {"yes_the_players_own_fly": True, "yes_the_users_own_fly": True,
                                                                       "no_it_fails": False}),
    "sub.blocks_drain": (Battle(mon(MEWTWO, ABSORB, maxhp=400, hp=100, spc=50), behind_doll, "m0", "m0"),
                         lambda s: s["0.rt.hp"] > 100, {"always_miss": False, "heal_unless_it_breaks": True}),
    "sub.blocks_dream_eater": (Battle(mon(MEWTWO, SPORE, DREAM_EATER, maxhp=400, hp=100, spc=50),
                                      mon(CHANSEY, SUBSTITUTE, maxhp=600, hp=600, **FAST), "m0 m1", "m0 m0", turns=2,
                                      rules="sub.blocks_status/sleep=works", Battle_Random_at_BattleEffect_Sleep=3),
                               lambda s: s["0.rt.hp"] > 100, {"it_always_misses": False, "it_hits_and_heals_unless": True}),
    # 300 / 200, or 75 / 50
    "dmg.scaling_needs_both": (hit({"atk": 303}, {"def": 203}, **NOT_CRITICAL), b_lost,
                               {"when_either_stat_is_above_255": 46, "only_when_both_stats_are_above": 45, "never_divided": 45}),
    # 998 before the limit
    "dmg.cap_exact": (hit({"atk": 645}, {"def": 19, "maxhp": 2000, "hp": 2000}, **NOT_CRITICAL), b_lost,
                      {"cap_999": 999, "cap_998": 998, "cap_1000": 1000, "no_cap": 1000}),
    # 65646 before the limit
    "dmg.u16_wrap_before_cap": (Battle(mon(MEWTWO, HYPER_BEAM, atk=521), mon(SNORLAX, SPLASH, **{"def": 1, "maxhp": 2000, "hp": 2000}),
                                       "m0", "m0", **SAME_DAMAGE),
                                b_lost, {"yes_it_wraps_at_65536": 112, "no_the_full_value_is_tested": 998}),
    # Defense 600 doubled is 300 after the division, or 44
    "dmg.reflect_overflow": (Battle(mon(MEWTWO, TACKLE, atk=400), mon(SNORLAX, REFLECT, **{"def": 600, **BIG, **FAST}), "m0", "m0",
                                    **SAME_DAMAGE), b_lost, {"it_wraps_around_to_a_very": 68, "no_overflow": 11}),
    # a roll of 0, by the computer, then 120
    "fixed.night_shade_psywave/psywave_range": (
        against_com(mon(SNORLAX, SPLASH, **BIG), mon(MEWTWO, PSYWAVE), Battle_Random_at_Battle_ResolveMoveDamage="0,120",
                    Battle_Random_at_PortRule_RollsPsywave="0,120", Battle_Random_at_RollBelow="0,120"),
        lambda s: lost(s, 0), {"player_1_com_0_up": 0, "1_up_to_1_5_x_level": 120, "1_up_to_1_5_x_level_for_both_sides": 1,
                               "50_to_150_of_the_users": 50}),
    # 51 of 256 with Mewtwo's Speed, 31 with Ditto's
    "crit.base_speed_source": (Battle(mon(DITTO, TRANSFORM, spd=5, **BIG), mon(MEWTWO, TACKLE, SPLASH, atk=50, **BIG), "m0 m0", "m1 m1",
                                      turns=2, Battle_Random_at_Battle_CheckCriticalHit=40),
                               b("unk_5B"), {"the_species_it_copied": 1, "its_original_species": 0}),
    "crit.transformed_stats": (Battle(mon(DITTO, TRANSFORM, atk=50, spd=5, **BIG),
                                      mon(MEWTWO, TACKLE, SPLASH, **{"atk": 400, "def": 200, **BIG}), "m0 m0", "m1 m1", turns=2, **CRITICAL),
                               lambda s: lost(s, 1) > 50, {"its_own_original_stats": False, "the_copied_stats": True}),
    "crit.ai_stats_without_statexp": (against_com(mon(SNORLAX, SPLASH, **{"def": 100, **BIG}), mon(MEWTWO, TACKLE, atk=400), **CRITICAL),
                                      lambda s: lost(s, 0) > 200, {"recalculated_without_stat_experience": False,
                                                                   "its_real_unmodified_stats_the_same": True}),
    # fully paralyzed on the second turn of Fly
    "par.full_para_interrupts": (Battle(mon(MEWTWO, FLY, status=PARALYZED, **FAST), mon(SNORLAX, SPLASH, spd=5), "m0 m0", "m0 m0",
                                        turns=2, Battle_Random_at_Battle_CheckMonCanAct="255,0"),
                                 flag(a("unk_4C"), IN_THE_AIR), {"bide_thrash_charging_trapping_fly": True,
                                                                 "bide_thrash_charging_and_trapping_fly": False,
                                                                 "bide_thrash_and_charging_the_foe": False}),
    "cnf.self_hit_vs_substitute": (self_hit(), dolls, {"opponents_substitute": (0, 35, 0), "own_substitute": (35, 0, 0),
                                                       "pokemon_itself": (0, 0, 35)}),
    "cnf.self_hit_sub_break_multihit": (
        Battle(mon(SNORLAX, SUBSTITUTE, spd=10, **{"atk": 900, "def": 100, **BIG}), mon(CHANSEY, SUPERSONIC, SUBSTITUTE, **FAST, **BIG),
               "m0 m0", "m0 m1", turns=2, rules="cnf.self_hit_vs_substitute=opponents_substitute",
               Battle_Random_at_Battle_CheckMonCanAct="0,255", Battle_Random_at_BattleEffect_Confuse=3),
        lambda s: (effect(0)(s), effect(1)(s)), {"the_confused_pokemons_own_effect": (0, 0x4F), "the_opponents_effect_is_erased": (0x4F, 0)}),
    # b's Double Team hides it from Hi Jump Kick
    "sub.crash_and_confusion_damage": (
        Battle(mon(SNORLAX, SUBSTITUTE, HI_JUMP_KICK, spd=10, atk=200, **BIG), mon(CHANSEY, SUBSTITUTE, SPLASH, **{"def": 200, **FAST, **BIG}),
               "m0 m1", "m0 m1", turns=2, Battle_RandomAccuracy=255, **SAME_DAMAGE),
        lambda s: tuple(n > 0 for n in dolls(s)), {"opponents_substitute": (False, True, False), "own_substitute": (True, False, False),
                                                   "real_hp": (False, False, True)}),
    # rolls of 200 on turn 1, 255 on turn 2
    "acc.swift_always_hits/accuracy": (Battle(mon(MEWTWO, SWIFT), mon(CHANSEY, DOUBLE_TEAM, SPLASH, **FAST, **BIG), "m0 m0", "m0 m1",
                                              turns=2, Battle_RandomAccuracy="200,255,255"),
                                       times_hurt, {"normal_roll": 0, "ignores_stages": 1, "it_never_misses": 2}),
    "heal.recover_bug": (Battle(mon(MEWTWO, RECOVER, maxhp=600, hp=345), idle, "m0", "m0"), a("hp"),
                         {"yes_they_fail_at_255_511": 345, "no_they_fail_only_at_full": 600}),
}
