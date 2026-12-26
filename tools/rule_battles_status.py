"""Battles for the rules of sleep, freeze, paralysis, poison, burns, confusion, flinching, side effects and Substitute
(tools/rule_battles.py). A tuple of battles gives a tuple of results."""
from rule_battle_kit import *  # noqa: F403
from rule_battles_stadium0 import BIG, CONFUSED, lost

TACKLE, DOUBLE_KICK, WRAP, STOMP, HEADBUTT, FURY_ATTACK = 33, 24, 35, 23, 29, 31
SWORDS_DANCE, FLY, CONFUSE_RAY, SUPERSONIC, DISABLE, THUNDER_WAVE, TOXIC_MOVE = 14, 19, 109, 48, 50, 86, 92
ICE_BEAM, FLAMETHROWER, FIRE_SPIN, HAZE, QUICK_ATTACK, ABSORB, DREAM_EATER = 58, 53, 83, 114, 98, 71, 138
SING, GROWL, LEER, COUNTER, BIDE, RAGE, TRANSFORM, DRAGON_RAGE, CLAMP = 47, 45, 43, 68, 117, 99, 144, 82, 128
ACID, AURORA_BEAM, BUBBLEBEAM, BUBBLE, CONSTRICT, PSYCHIC, BITE, LOW_KICK = 51, 62, 61, 145, 132, 94, 44, 67
ROCK_SLIDE, WATERFALL, SKY_ATTACK, DIZZY_PUNCH, TRI_ATTACK = 157, 127, 143, 146, 161
FIRE_BLAST, THUNDER, POISON_STING, SLUDGE, PIKACHU = 126, 87, 40, 124, 25
POISONED, BURNED, FROZEN, PARALYZED = 0x08, 0x10, 0x20, 0x40
IN_THE_AIR, TRAPPING, FLINCHED, RAGING, DOLL = 0x40, 0x20, 0x08, 0x40, 0x10

ROLL = "Battle_Random_at_"
ALWAYS = {ROLL + "BattleEffect_SecondaryStatusChance": 0}
LONG_SLEEP = {ROLL + "BattleEffect_Sleep": 7}
LASTS = "slp.duration=one_to_seven"


def after(action, what):
    """what of the state after the n-th action, counted from 0"""
    return lambda s: what(s["all"][action])


def both(*looks):
    return lambda s: tuple(look(s) for look in looks)


def stage(side, stat):
    return lambda s: s[f"{side}.rt.stage_{stat}"]


status = b("status")
flinched = flag(b("unk_4C"), FLINCHED)
doll = flag(b("unk_4D"), DOLL)


# a's move on a slow Snorlax that does nothing
def side_effect(move, roll, effect, rules="", **target):
    return Battle(mon(MEWTWO, move, atk=60, spc=60, spd=10, **BIG),
                  mon(SNORLAX, SPLASH, **{**BIG, **FAST, **target}), "m0", "m0",
                  rules=rules, **{ROLL + effect: roll})


def lowers(move, stat, options):
    # 50 of 256 is inside 33% and outside 10%
    return side_effect(move, 50, "BattleEffect_LowerStat"), stage(1, stat), options


def flinches(move, roll, options, turns="m0"):
    return side_effect(move, roll, "BattleEffect_Flinch"), flinched, options


def poisons(move, roll, options):
    return side_effect(move, roll, "BattleEffect_Poison"), lambda s: s["1.rt.status"] != 0, options


def burns_or_paralyzes(move, roll, options):
    return side_effect(move, roll, "BattleEffect_SecondaryStatusChance"), lambda s: s["1.rt.status"] != 0, options


# b makes a Substitute, then a uses its moves on it
def on_doll(a_mon, acts_a="m0", turns=1, b_maxhp=600, b_moves=(SUBSTITUTE, SPLASH), acts_b="m0 m1 m1 m1", rules="", **rolls):
    return Battle(a_mon, mon(CHANSEY, *b_moves, maxhp=b_maxhp, hp=b_maxhp, spd=900, atk=100, **{"def": 100}),
                  acts_a, " ".join(acts_b.split()[:turns]), turns=turns, rules=rules, **rolls)


# Ice Beam freezes the slower b before it acts
def frozen(second, b_moves=(SWORDS_DANCE,), acts_b="m0 m0", turns=2, rules="", **more):
    return Battle(mon(MEWTWO, ICE_BEAM, second, SPLASH, spd=900, spc=50, **BIG),
                  mon(SNORLAX, *b_moves, spd=10, atk=50, **BIG), "m0 m1 m2 m2"[:turns * 3 - 1], acts_b, turns=turns,
                  rules=rules, **ALWAYS, **more)


# the second turn's full paralysis, in the middle of something
def paralyzed(move, other=SPLASH):
    return Battle(mon(SNORLAX, move, other, status=PARALYZED, spd=900, atk=40, **BIG), mon(CHANSEY, SPLASH, spd=5, **BIG),
                  "m0 m0", "m0 m0", turns=2, Battle_Random_at_Battle_CheckMonCanAct="255,0",
                  Battle_Random_at_BattleEffect_Trap=1)


def confused(acts="m0", roll=255, **a_fields):
    return Battle(mon(SNORLAX, SPLASH, **{"atk": 100, "def": 100, "spd": 10, **BIG, **a_fields}),
                  mon(CHANSEY, SUPERSONIC, **FAST), acts, "m0", rules="", Battle_Random_at_BattleEffect_Confuse=3,
                  Battle_Random_at_Battle_CheckMonCanAct=roll, Battle_Random_at_Battle_ApplyDamageRandomFactor=217)


def residual(state, **fields):
    return Battle(mon(SNORLAX, SPLASH, status=state, spd=900, **fields), idle, "m0", "m0")


BATTLES = {
    # 7 is one of 1 to 7 and 3 of 1 to 3; in the last option it is rolled again, and 2 stands
    "slp.duration": (Battle(mon(SNORLAX, SPORE), mon(CHANSEY, SPLASH, **FAST), "m0", "m0",
                            Battle_Random_at_BattleEffect_Sleep="7,2"),
                     status, {"one_to_seven": 7, "one_to_three": 3, "1_to_3_turns_but_1": 2,
                              "one_to_four": 4}),
    "slp.act_on_wake": (Battle(mon(SNORLAX, SWORDS_DANCE, status=1), idle, "m0", "m0"), stage(0, "atk"),
                        {"waking_up_uses_the_whole_turn": 7, "the_pokemon_wakes_up_and_moves": 9}),
    # asleep, b asks for its second move: (the move stored, the slot highlighted)
    "slp.sleep_talk_like_locks": (Battle(mon(MEWTWO, SPLASH), mon(SNORLAX, SPLASH, SWORDS_DANCE, status=5), "m0", "m1"),
                                  both(b("used_move"), lambda s: s["1.unk_0C"]),
                                  {"battle_menu_but_fight_offers": (0, 0), "battle_menu_but_the_chosen_move": (0, 1),
                                   "a_move_is_chosen_normally_every": (SWORDS_DANCE, 1)}),
    # Spore on a Hyper Beam user: alone, and with a teammate asleep
    "slp.recharge_cleared_by_sleep": (
        tuple(Battle(mon(MEWTWO, SPORE, **BIG), [mon(SNORLAX, HYPER_BEAM, atk=50, **FAST)] + rest, "m0", "m0",
                     **LONG_SLEEP) for rest in ([], [mon(CHANSEY, SPLASH, status=5)])),
        b_owes_recharge, {"always_cancelled": (False, False), "kept_if_clause_blocks": (False, True),
                          "the_recharge_is_still_owed": (True, True),
                          "the_recharge_runs_out_asleep": (True, True)}),
    "slp.on_recharging": (Battle(mon(MEWTWO, SPORE, spd=10, **BIG), mon(SNORLAX, HYPER_BEAM, atk=50, status=PARALYZED, **FAST), "m0",
                                 "m0", **LONG_SLEEP),
                          status, {"always_hits_and_replaces_any_other": 3, "no_special_case": PARALYZED}),
    "slp.status_vs_miss_message": (Battle(mon(MEWTWO, SPORE), mon(SNORLAX, SPLASH, status=5, **FAST), "m0", "m0",
                                          Battle_RandomAccuracy=255),
                                   lambda s: any("already" in t for e in s["all"] for t in texts(e)),
                                   {"existing_status_first_then_accuracy": True, "immunity_then_a_miss_then": False}),
    # Hyper Beam, then Ice Beam. Does b owe the recharge, at once and a turn later?
    "frz.player_enemy_recharge_asymmetry": (
        Battle(mon(MEWTWO, ICE_BEAM, SPLASH, **BIG), mon(SNORLAX, HYPER_BEAM, atk=50, **FAST, **BIG), "m0 m1", "m0 m0",
               turns=2, **ALWAYS),
        both(after(1, b_owes_recharge), b_owes_recharge),
        {"cancelled_for_the_com_kept": (True, True), "cancelled_for_both_sides": (False, False),
         "kept_for_both_sides_but_simply": (True, False)}),
    # b's status after turns 1, 2 and 3
    "frz.thaw_chance": (frozen(SPLASH, turns=3, acts_b="m0 m0 m0", Battle_Random_at_PortRule_ThawsBeforeMoving=0,
                               Battle_Random_at_PortRule_OrdersAreIn=0),
                        both(after(1, status), after(3, status), status),
                        {"never_freeze_lasts_until_a_fire": (FROZEN, FROZEN, FROZEN),
                         "25_256_9_8_at_the_end": (FROZEN, FROZEN, 0), "20_before_each_move_attempt": (0, 0, 0)}),
    "frz.fire_spin_thaw": (frozen(FIRE_SPIN), status,
                           {"fire_spin_does_not_thaw": FROZEN, "fire_spin_thaws_like_any_damaging": 0}),
    "frz.haze_thaw": (frozen(HAZE), stage(1, "atk"),
                      {"thaws_the_foe_which_can_still": 9, "thaws_the_foe_which_loses": 7}),
    # Frozen on turn 2 with Swords Dance stored, b asks for Quick Attack as Flamethrower comes: (b's Attack stage, a hurt)
    "frz.defrost_uses_stale_move": (
        Battle(mon(MEWTWO, SPLASH, ICE_BEAM, FLAMETHROWER, spd=900, spc=50, **BIG),
               mon(SNORLAX, SWORDS_DANCE, QUICK_ATTACK, spd=10, atk=50, **BIG), "m0 m1 m2", "m0 m0 m1", turns=3, **ALWAYS),
        both(stage(1, "atk"), lambda s: lost(s, 0) > 0),
        {"the_move_stored_before_it_froze": (11, False), "the_move_in_the_slot_highlighted": (9, True),
         "the_move_the_player_chose_this": (9, False)}),
    "par.electric_immune": (Battle(mon(MEWTWO, THUNDER_WAVE), mon(PIKACHU, SPLASH), "m0", "m0"), status,
                            {"not_altogether": PARALYZED, "fully_immune_to_paralysis": 0}),
    "par.speed_cut": (Battle(mon(MEWTWO, SPLASH, spd=200, status=PARALYZED), idle, "m0", "m0"), a("spd"),
                      {"speed_4": 50, "speed_2": 100}),
    # (still in the air, still holding, still raging)
    "par.full_para_interrupts": (
        (paralyzed(FLY), paralyzed(WRAP), paralyzed(RAGE)),
        lambda s: s["0.rt.unk_4C"] & (IN_THE_AIR | TRAPPING) | s["0.rt.unk_4D"] & RAGING and True or False,
        {"bide_thrash_charging_trapping_fly": (True, False, True),
         "bide_thrash_charging_and_trapping_fly": (False, False, True),
         "bide_thrash_and_charging_the_foe": (False, True, True),
         "bide_thrash_and_charging_thrash_can": (False, True, False)}),
    "brn.damage": (residual(BURNED, maxhp=400, hp=400), lambda s: lost(s, 0), {"1_16_of_max_hp": 25, "1_8_of_max_hp": 50}),
    "psn.damage": (residual(POISONED, maxhp=400, hp=400), lambda s: lost(s, 0), {"1_16_of_max_hp": 25, "1_8_of_max_hp": 50}),
    "psn.min_residual_zero": (residual(POISONED, maxhp=7, hp=7), lambda s: s["0.rt.hp"], {"at_least_1_damage": 6, "can_be_0": 7}),
    # one HP a step: 1 + 2 + ... + 17, or the last two at 15. (The wrap takes 256 turns.)
    # b leaves after two steps and comes back: whether it is badly poisoned, and the steps, three of them since
    "psn.toxic_on_switch": (
        Battle(mon(MEWTWO, TOXIC_MOVE, SPLASH, **FAST), [mon(CHANSEY, SPLASH, **BIG), mon(SNORLAX, SPLASH, **BIG)],
               "m0 m1 m1 m1 m1", "m0 m0 s1 s0 m0", turns=5),
        both(flag(b("unk_4E"), TOXIC), lambda s: s["1.rt.unk_51"]),
        {"it_becomes_regular_poison": (False, 2), "it_stays_bad_poison_and_restarts": (True, 3)}),
    "psn.toxic_counter_overflow": (
        Battle(mon(SNORLAX, SPLASH, maxhp=15, hp=2000, spd=900), mon(CHANSEY, TOXIC_MOVE, SPLASH, spd=5),
               " ".join(["m0"] * 18), " ".join(["m0"] + ["m1"] * 17), turns=18),
        lambda s: 2000 - s["0.rt.hp"],
        {"wraps_to_0_which_then_counts": 153, "wraps_to_0_which_gives_one": 153, "cannot_happen_the_counter_stops": 150}),
    "cnf.self_hit_chance": (confused(roll=150), lambda s: lost(s, 0) > 0, {"50": True, "33": False}),
    # ((2 * 100 / 5 + 2) * 40 * 100 / 100) / 50 + 2 = 35, and 217/255 of it
    "cnf.self_hit_damage/formula": (confused(roll="255,217"), lambda s: lost(s, 0),
                                    {"power_40_own_attack_against_own": 35, "power_40_own_stats": 29}),
    # confused on turn 1, its move disabled on turn 2 before it acts
    "cnf.skips_disabled_check": (
        Battle(mon(SNORLAX, SWORDS_DANCE, spd=10), mon(CHANSEY, SUPERSONIC, DISABLE, **FAST), "m0 m0", "m0 m1", turns=2,
               Battle_Random_at_BattleEffect_Confuse=3, Battle_Random_at_BattleEffect_Disable="0,3",
               Battle_Random_at_Battle_CheckMonCanAct=0),
        stage(0, "atk"), {"the_players_pokemon_can_use": 11, "a_disabled_move_is_always_stopped": 9}),
    # A flinch on a after its Hyper Beam: is turn 2 lost to it? (Stadium's case, both sides locked, can't be set up.)
    "fln.when_target_moved_first": (
        Battle(mon(SNORLAX, HYPER_BEAM, atk=30, **FAST, **BIG), mon(CHANSEY, HEADBUTT, atk=30, **BIG), "m0 m0", "m0 m0",
               turns=2, Battle_Random_at_BattleEffect_Flinch=0),
        lambda s: any("flinch" in t for e in s["all"] for t in texts(e)),
        {"carries_over_if_the_player": True, "carries_over_if_both_pokemon_are": False, "a_flinch_never_carries_over": False}),
    # (marked after the flinch move, and still after the sleeping turn)
    "fln.sleep_freeze_flag": (Battle(mon(SNORLAX, HEADBUTT, atk=30, **FAST), mon(SNORLAX, SPLASH, status=5, **BIG), "m0", "m0",
                                     Battle_Random_at_BattleEffect_Flinch=0),
                              both(after(0, flinched), flinched),
                              {"it_is_marked_but_the_lost": (True, True), "sleeping_and_frozen_pokemon_cannot_be": (False, False),
                               "it_is_marked_but_the_flinch": (True, False)}),

    # Substitute. (healed by a first hit that the doll survives, and by one that breaks it)
    "sub.blocks_drain": (
        tuple(on_doll(mon(MEWTWO, ABSORB, maxhp=900, hp=100, spc=300), b_maxhp=hp) for hp in (999, 40)),
        lambda s: s["0.rt.hp"] > 100,
        {"always_miss": (False, False), "heal_unless_it_breaks": (True, False), "always_heal": (True, True)}),
    "sub.blocks_dream_eater": (
        tuple(on_doll(mon(MEWTWO, SPORE, DREAM_EATER, maxhp=900, hp=100, spc=100), "m0 m1", turns=2, b_maxhp=hp,
                      rules="sub.blocks_status/sleep=works " + LASTS, **LONG_SLEEP) for hp in (999, 40)),
        lambda s: s["0.rt.hp"] > 100,
        {"it_always_misses": (False, False), "it_hits_and_heals_unless": (True, False), "it_hits_and_always_heals": (True, True)}),
    # Double Kick, each kick more than the doll's 25: b is left with 75, or less
    "sub.break_ends_multihit": (on_doll(mon(MEWTWO, DOUBLE_KICK, atk=400), b_maxhp=100), lambda s: s["1.rt.hp"] < 75,
                                {"no_the_move_ends_after": False, "yes_the_remaining_strikes_hit": True}),
    # Spore, then Sing: asleep after each
    "sub.blocks_status/sleep": (on_doll(mon(MEWTWO, SPORE, SING, spd=10), "m0 m1", turns=2, **LONG_SLEEP),
                                both(after(1, lambda s: s["1.rt.status"] != 0), lambda s: s["1.rt.status"] != 0),
                                {"works": (True, True), "fails": (False, False), "yes_except_sing": (False, True)}),
    "sub.blocks_stat_drops": (on_doll(mon(MEWTWO, LEER, GROWL, spd=10), "m0 m1", turns=2),
                              both(stage(1, "def"), stage(1, "atk")),
                              {"a_substitute_blocks_all_of_them": (7, 7), "a_substitute_blocks_all_but_sound": (7, 6)}),
    "sub.blocks_status/confusion": (on_doll(mon(MEWTWO, CONFUSE_RAY, SUPERSONIC, spd=10), "m0 m1", turns=2),
                                    both(after(1, flag(b("unk_4C"), CONFUSED)), flag(b("unk_4C"), CONFUSED)),
                                    {"yes_both_fail": (False, False), "confuse_ray_fails_supersonic_works": (False, True)}),
    "sub.counter_interaction/counter": (
        on_doll(mon(SNORLAX, SPLASH, TACKLE, spd=10, atk=100, **BIG), "m0 m1", turns=2, b_moves=(SUBSTITUTE, COUNTER),
                acts_b="m0 m1"),
        lambda s: lost(s, 0) > 0, {"yes_the_full_calculated_damage": True, "no_counter_fails": False}),
    "sub.counter_interaction/bide": (
        on_doll(mon(SNORLAX, SPLASH, TACKLE, spd=10, atk=60, **BIG), "m0 m1 m1 m1", turns=4, b_moves=(SUBSTITUTE, BIDE),
                Battle_Random_at_BattleEffect_Bide=0),
        lambda s: lost(s, 0) > 0, {"yes_the_full_calculated_damage": True, "no_nothing_is_stored": False}),
    # Dragon Rage's 40 against a doll of 40
    "sub.zero_hp_survives": (on_doll(mon(MEWTWO, DRAGON_RAGE, spd=10), b_maxhp=160), doll,
                             {"no_it_stays_up_with_0": True, "yes_it_breaks": False}),
    "sub.blocks_mimic_transform_disable/transform": (on_doll(mon(DITTO, TRANSFORM, spd=10)), flag(a("unk_4E"), TRANSFORMED),
                                                     {"yes_transform_works": True, "no_transform_fails": False}),
    "sub.break_nullifies_side_effects/rage_start": (on_doll(mon(MEWTWO, RAGE, atk=400, spd=10), b_maxhp=100),
                                                    flag(a("unk_4D"), RAGING),
                                                    {"no_the_user_is_not_raging": False, "yes_rage_is_active": True}),
    # Wrap leaves the doll up; after the hold, Clamp breaks it: held after turn 1, and after turn 3
    "sub.trapping": (
        on_doll(mon(SNORLAX, WRAP, CLAMP, SPLASH, atk=20, spc=999, spd=10), "m0 m2 m1", turns=3, b_maxhp=340,
                Battle_Random_at_BattleEffect_Trap=0),
        both(after(1, flag(a("unk_4C"), TRAPPING)), flag(a("unk_4C"), TRAPPING)),
        {"yes_always_even_after_the_substitute": (True, True), "yes_unless_the_first_hit_breaks": (True, False),
         "only_if_the_hit_breaks": (False, True), "never": (False, False)}),
    # five strikes rolled; the third (21 HP each) breaks the doll of 50 and, in this game, ends the move
    "sub.break_message_multihit": (
        on_doll(mon(SNORLAX, FURY_ATTACK, atk=120, spd=10), b_maxhp=200, Battle_Random_at_BattleEffect_MultiHit=3),
        lambda s: [n for n in "35" if any(f"{n} time" in t for e in s["all"] for t in texts(e))],
        {"the_rolled_count": ["5"], "the_real_number_of_strikes": ["3"]}),

    # Side effects
    # a roll of 50, and one inside 10%: with separate Sp. Def, and without, where the 10% on Defense stand in for the last
    "sec.stat_moves/acid": (side_effect(ACID, 50, "BattleEffect_LowerStat").also(
                                side_effect(ACID, 20, "BattleEffect_LowerStat", rules="stat.special_split=sp_atk_sp_def"),
                                side_effect(ACID, 20, "BattleEffect_LowerStat")),
                            lambda s: tuple(e["1.rt.stage_def"] for e in (s, *s["also"])),
                            {"chance_33_percent": (6, 6, 6), "chance_10_percent": (7, 6, 6),
                             "chance_10_percent_special_defense": (7, 7, 6)}),
    # with separate Sp. Def, and without, where the 33% stand in for the 10%
    "sec.stat_moves/psychic": (side_effect(PSYCHIC, 50, "BattleEffect_LowerStat", rules="stat.special_split=sp_atk_sp_def").also(
                                   side_effect(PSYCHIC, 50, "BattleEffect_LowerStat")),
                               lambda s: (s["1.rt.stage_spc"], s["also"][0]["1.rt.stage_spc"]),
                               {"chance_33_percent": (6, 6), "chance_10_percent": (7, 6)}),
    "sec.stat_moves/aurora_beam": lowers(AURORA_BEAM, "atk", {"chance_33_percent": 6, "chance_10_percent": 7}),
    "sec.stat_moves/bubble_beam": lowers(BUBBLEBEAM, "spd", {"chance_33_percent": 6, "chance_10_percent": 7}),
    "sec.stat_moves/bubble": lowers(BUBBLE, "spd", {"chance_33_percent": 6, "chance_10_percent": 7}),
    "sec.stat_moves/constrict": lowers(CONSTRICT, "spd", {"chance_33_percent": 6, "chance_10_percent": 7}),
    "sec.flinch_moves/bite": flinches(BITE, 50, {"chance_10_percent": False, "chance_30_percent": True}),
    "sec.flinch_moves/rock_slide": flinches(ROCK_SLIDE, 0, {"never_flinches": False, "chance_30_percent": True}),
    "sec.flinch_moves/low_kick": flinches(LOW_KICK, 0, {"chance_30_percent": True, "never_flinches": False}),
    "sec.flinch_moves/waterfall": flinches(WATERFALL, 0, {"never_flinches": False, "20_target_flinches": True}),
    "sec.flinch_moves/sky_attack": (
        Battle(mon(MEWTWO, SKY_ATTACK, atk=60, spd=10, **BIG), mon(SNORLAX, SPLASH, **BIG, **FAST), "m0 m0", "m0 m0", turns=2,
               Battle_Random_at_BattleEffect_Flinch=0),
        flinched, {"never_flinches": False, "30_target_flinches": True}),
    "sec.confusion_moves/dizzy_punch": (side_effect(DIZZY_PUNCH, 0, "BattleEffect_ConfuseChance"), flag(b("unk_4C"), CONFUSED),
                                        {"never_confuses": False, "chance_20_percent": True}),
    "sec.fire_moves_burn/fire_blast": burns_or_paralyzes(FIRE_BLAST, 50, {"chance_30_percent": True, "chance_10_percent": False}),
    "sec.thunder_moves_par/thunder": burns_or_paralyzes(THUNDER, 50, {"chance_10_percent": False, "chance_30_percent": True}),
    "sec.poison_moves/poison_sting": poisons(POISON_STING, 60, {"chance_20_percent": False, "chance_30_percent": True}),
    "sec.poison_moves/sludge": poisons(SLUDGE, 90, {"chance_40_percent": True, "chance_30_percent": False}),
    "sec.sheer_status_on_sub_break": (on_doll(mon(MEWTWO, ACID, atk=400, spd=10), b_maxhp=100,
                                              Battle_Random_at_BattleEffect_LowerStat=0),
                                      stage(1, "def"), {"no_the_breaking_hit_has": 7, "no_except_for_acid_and_tri": 6}),
    # the chance comes up, the pick is freeze
    "sec.tri_attack/status": (side_effect(TRI_ATTACK, "0,1", "PortRule_RollTriAttack"), status,
                              {"none": 0, "chance_20_percent": FROZEN}),
    # freeze on an Ice type
    "sec.tri_attack/type": (
        Battle(mon(MEWTWO, TRI_ATTACK, atk=60), mon(SNORLAX, SPLASH, type1=25, type2=25, **BIG), "m0", "m0",
               rules="sec.tri_attack/status=chance_20_percent", Battle_Random_at_PortRule_RollTriAttack="0,1"),
        status, {"no_type_is_protected": FROZEN, "each_type_resists_its_own": 0}),
    # no chance, the pick is burn
    "sec.tri_attack/thaw": (Battle(mon(MEWTWO, TRI_ATTACK), mon(SNORLAX, SPLASH, status=FROZEN, **BIG), "m0", "m0",
                                   rules="sec.tri_attack/status=chance_20_percent",
                                   Battle_Random_at_PortRule_RollTriAttack="255,0"),
                            status, {"never_thaws": FROZEN, "thaws_one_time_in_three": 0}),
}
