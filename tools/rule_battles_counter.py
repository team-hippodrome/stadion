"""Battles for the rules on Counter, Bide, Rage, Leech Seed, multi-hit moves, one-hit KOs, recoil and healing
(tools/rule_battles.py)."""
from rule_battle_kit import *  # noqa: F403
from rule_battles_stadium0 import BIG, SAME_DAMAGE, lost

DOUBLE_SLAP, GUILLOTINE, JUMP_KICK, TACKLE, TAKE_DOWN, DOUBLE_EDGE, SONICBOOM, DISABLE, ABSORB = 3, 12, 26, 33, 36, 38, 49, 50, 71
LEECH_SEED, TOXIC_MOVE, ROAR, NIGHT_SHADE, RECOVER, RAGE, DIG, TELEPORT, SUPERSONIC, ROCK_THROW = (
    73, 92, 46, 101, 105, 99, 91, 100, 48, 88)
BIDE, COUNTER, HAZE, DOUBLE_KICK, TWINEEDLE, SWIFT, DREAM_EATER, LEECH_LIFE, REST, EXPLOSION, HI_JUMP_KICK, STRUGGLE = (
    117, 68, 114, 24, 41, 129, 138, 141, 156, 153, 136, 165)
METRONOME, THUNDER_WAVE = 118, 86
SLEEP, POISONED, BURNED, PARALYZED = 3, 0x08, 0x10, 0x40  # status
SEEDED, BIDING = 0x80, 0x01

ROLLS_2 = {"Battle_Random_at_BattleEffect_Bide": 0}  # Bide lets go on the 3rd turn
ROLLS_3 = {"Battle_Random_at_BattleEffect_Bide": 1}  # or on the 4th
BULKY = {"maxhp": 900, "hp": 900}
# the last damage stays through status moves and lost turns, as Red and Blue have it
KEPT = "dmg.last_damage_cleared_by_status_moves=few_moves"


def battle(a, b, acts_a="m0", acts_b="m0", turns=1, rules="", **rolls):
    """with one damage value for every hit"""
    return Battle(a, b, acts_a, acts_b, turns=turns, rules=rules, **{**SAME_DAMAGE, **rolls})


def slow(species, *moves, **fields):
    return mon(species, *moves, **{"spd": 50, **BULKY, **fields})


def fast(species, *moves, **fields):
    return mon(species, *moves, **{"spd": 500, **BULKY, **fields})


def falls(s, side):
    """what the side lost, one number for every action that cost it HP"""
    hp = [s["all"][0][f"{side}.rt.max_hp"]] + [e[f"{side}.rt.hp"] for e in s["all"]]
    start = s["all"][0][f"{side}.rt.hp"]
    hp[0] = max(hp[0] if side == 1 else start, start)
    return [was - now for was, now in zip(hp, hp[1:]) if now < was]


def times_fell(side):
    return lambda s: len(falls(s, side))


def both_hp(s):
    return lost(s, 0), lost(s, 1)


def said(words):
    return lambda s: any(words in t for e in s["all"] for t in texts(e))


def b_fainted(s):
    return s["1.rt.hp"] == 0


# a's Counter against what b does
def counter(move, a=SNORLAX, b=CHANSEY, **more):
    return battle(slow(a, COUNTER, atk=100), fast(b, move, atk=100), **more)


# b hits a, then can't move while a uses Counter
def counter_late():
    return battle(fast(SNORLAX, SPLASH, COUNTER), fast(CHANSEY, TACKLE, atk=100, spd=900, status=PARALYZED), "m0 m1", "m0 m0",
                  turns=2, rules=KEPT, Battle_Random_at_Battle_CheckMonCanAct="255,0")


def counter_lands_on(s):  # turn 1 (Rock Throw), turn 2 (Swift)
    hp = [s["all"][1]["1.rt.hp"], s["all"][3]["1.rt.hp"]]
    return hp[0] < 900, hp[1] < hp[0]


# The computer plays b and is fully paralyzed on the second turn: the power in its move data, and whether Counter lands
def scan():
    return Battle(fast(SNORLAX, SPLASH, COUNTER), fast(CHANSEY, TACKLE, SPLASH, atk=100, spd=900, status=PARALYZED), "m0 m1",
                  None, turns=2, rules=KEPT, Battle_Random_at_Battle_CheckMonCanAct="255,0", **SAME_DAMAGE)


def scanned(s):
    return int(s["1.rt.moveCache"][2:4], 16), b_hurt(s)


# Bide against a Tackle that comes once, on the second turn; on the third b is fully paralyzed
def bide_one_hit():
    return battle(slow(SNORLAX, BIDE), fast(CHANSEY, SPLASH, TACKLE, atk=100, status=PARALYZED), "m0 m0 m0", "m0 m1 m0",
                  turns=3, rules=KEPT, Battle_Random_at_Battle_CheckMonCanAct="255,255,0", **ROLLS_2)


def bide_ratio(s):
    return round(lost(s, 1) / max(lost(s, 0), 1))


# a's Bide holds 553 when its foe faints of poison; the next one takes what is let go
def bide_after_faint():
    return battle([slow(SNORLAX, BIDE, spd=500, **{"def": 20}), idle],
                  [mon(CHANSEY, TACKLE, SPLASH, atk=250, spd=50, maxhp=160, hp=20, status=POISONED),
                   mon(CHANSEY, SPLASH, spd=50, maxhp=2000, hp=2000)],
                  "m0 m0 m0", "m0 m1 s1 m0", turns=3, rules="bide.damage_accounting/no_new_damage=nothing", **ROLLS_2)


# the computer's Bide against a player whose Pokémon faints of poison with little HP left
def alarm():
    return Battle([mon(SNORLAX, SPLASH, spd=50, maxhp=400, hp=20, status=POISONED), slow(SNORLAX, SPLASH)],
                  fast(CHANSEY, BIDE), "m0 s1 m0", None, turns=2,
                  rules="bide.damage_accounting/source=only_damage_from_attacks_it_received "
                        "bide.damage_accounting/no_new_damage=nothing", **ROLLS_3, **SAME_DAMAGE)


# a's Rage, then b's move
def rage(b_move, a=None, turns=1, **more):
    return battle(a or fast(SNORLAX, RAGE, atk=100, **{"def": 100}), slow(SNORLAX, b_move, atk=100, **{"def": 100}),
                  " ".join(["m0"] * turns), " ".join(["m0"] * turns), turns=turns, **more)


def stage(s):
    return s["0.rt.stage_atk"]


# Turn 1: Rage, and b confuses a. Turn 2: a hurts itself. Turn 3: what Rage does now
def rage_confused():
    return battle(fast(SNORLAX, RAGE, atk=100, **{"def": 100}), slow(SNORLAX, SUPERSONIC, SPLASH, **{"def": 100}), "m0 m0 m0",
                  "m0 m1 m1", turns=3, Battle_Random_at_Battle_CheckMonCanAct="255,0",
                  Battle_Random_at_BattleEffect_Confuse=3)


def seed():
    return battle(fast(MEWTWO, LEECH_SEED, SPLASH), slow(SNORLAX, SPLASH, maxhp=400, hp=400), "m0 m1", "m0 m0", turns=2)


# b is badly poisoned, then seeded
def seed_toxic():
    return battle(fast(MEWTWO, TOXIC_MOVE, LEECH_SEED, SPLASH, maxhp=400, hp=100), slow(SNORLAX, SPLASH, maxhp=400, hp=400),
                  "m0 m1 m2", "m0 m0 m0", turns=3)


# damage after a move is on the HP bar only when the next action begins
def on_next(turns, side):
    return lambda s: s["all"][2 * turns][f"{side}.rt.hp"]


# strikes of a move whose number the game and the 35 in 100 draw differently
ODDS = {"Battle_Random_at_BattleEffect_MultiHit": 3, "Battle_Random_at_PortRule_StrikeCount": 7}


def twineedle(rolls):
    return battle(fast(SNORLAX, TWINEEDLE, atk=100), slow(SNORLAX, SPLASH, **{"def": 100}),
                  Battle_Random_at_BattleEffect_Poison=rolls)


def poisoned_b(s):
    return s["1.rt.status"] == POISONED


def ohko(a=None, b=None, **more):
    return battle(a or fast(SNORLAX, GUILLOTINE), b or slow(SNORLAX, SPLASH), **more)


# b hides behind a Substitute, then a's move
def behind(a_move, sub_maxhp=900):
    return battle(slow(SNORLAX, SPLASH, a_move, spd=400, atk=100), fast(CHANSEY, SUBSTITUTE, SPLASH, maxhp=sub_maxhp, hp=sub_maxhp,
                                                                        **{"def": 100}), "m0 m1 m0", "m0 m1 m1", turns=3)


def a_hits(move, b_hp=900, a=None, b=None, **more):
    return battle(a or fast(SNORLAX, move, atk=100), b or slow(SNORLAX, SPLASH, hp=b_hp, **{"def": 100}), **more)


# Turn 1: a faints b's first. Turn 2: its last
def two_knockouts():
    return battle(fast(SNORLAX, DOUBLE_EDGE, atk=200), [slow(SNORLAX, SPLASH, hp=40), slow(SNORLAX, SPLASH, hp=40)], "m0 m0",
                  "s1 m0", turns=2)


def rest():
    return battle(fast(SNORLAX, REST, TACKLE, hp=50, atk=100), slow(SNORLAX, SPLASH), "m0 m1 m1 m1", "m0 m0 m0 m0", turns=4)


BATTLES = {
    "counter.types": (battle(slow(SNORLAX, COUNTER), fast(CHANSEY, ROCK_THROW, SWIFT, atk=100), "m0 m0", "m0 m1", turns=2,
                             rules="type.physical_special_split=by_move"),
                      counter_lands_on, {"normal_and_fighting_moves_only": (False, True), "all_moves_of_physical_types": (True, True),
                                         "all_physical_moves_by_move_category": (True, False)}),
    # Counter's accuracy roll is 255, again and again
    "counter.priority_accuracy/accuracy": (counter(TACKLE, Battle_RandomAccuracy="0,255,255,255"), b_hurt,
                                           {"rolls_accuracy": False, "never_rolls_ignores_accuracy_evasion": True}),
    # Roar has priority -1 here, so the faster Counter comes before it or falls behind
    "counter.priority_accuracy/priority": (battle(fast(SNORLAX, COUNTER), slow(CHANSEY, ROAR),
                                                  rules="sm.roar_whirlwind=force_a_random_switch_but_only"),
                                           lambda s: any("counter" in t for t in texts(s["all"][0])),
                                           {"priority_1": True, "priority_5": False}),
    "counter.counters_self_hit": (
        battle(fast(SNORLAX, SUPERSONIC, COUNTER), slow(SNORLAX, SPLASH), "m0 m1", "m0 m0", turns=2,
               Battle_Random_at_Battle_CheckMonCanAct="0,255", Battle_Random_at_BattleEffect_Confuse=3),
        times_fell(1), {"yes_for_twice_the_self_hit": 2, "no": 1}),
    "counter.vs_ghost": (counter(TACKLE, b=GENGAR), b_hurt,
                         {"yes_it_ignores_the_type_chart": True, "no_ghost_types_are_immune": False}),
    "counter.fixed_damage/night_shade": (counter(NIGHT_SHADE, a=MEWTWO), lambda s: lost(s, 1), {"no": 0, "yes": 200}),
    "counter.fixed_damage/sonicboom": (counter(SONICBOOM), lambda s: lost(s, 1), {"yes_for_40_damage": 40, "no": 0}),
    "counter.last_move_or_damage/stale_damage": (counter_late(), b_hurt, {"yes": True, "no_only_damage_taken": False}),
    "counter.last_move_or_damage/called_move": (counter(METRONOME, Battle_Random_at_Battle_Effect_Metronome=TACKLE), b_hurt,
                                                {"yes_the_called_move_is_judged": True, "no_counter_fails": False}),
    # b digs while the damage of its Tackle is still there
    "counter.vs_fly_dig_and_sub": (battle(fast(SNORLAX, SPLASH, COUNTER), slow(CHANSEY, TACKLE, DIG, atk=100, spd=400), "m0 m1", "m0 m1",
                                          turns=2, rules="counter.types=all_moves_of_physical_types " + KEPT),
                                   b_hurt, {"yes_it_misses": False, "no_it_hits_anyway": True}),
    # Counter returns what Leech Life took, or half of it doubled
    "counter.returns_drain_halved": (
        battle(slow(SNORLAX, COUNTER), fast(SNORLAX, LEECH_LIFE, atk=110), rules="counter.types=all_moves_of_physical_types"),
        lambda s: lost(s, 1) == 2 * lost(s, 0),
        {"the_halved_value_so_counter_returns": False, "the_full_hp_lost_doubled": True}),
    # Guillotine breaks into the Substitute
    "counter.fixed_damage/ohko": (
        battle(fast(SNORLAX, SUBSTITUTE, COUNTER, spd=400), slow(SNORLAX, SPLASH, GUILLOTINE, spd=500), "m0 m1", "m0 m1", turns=2),
        b_fainted, {"guillotine_and_horn_drill_if": True, "none": False}),
    "counter.vs_bide_release": (
        battle(fast(SNORLAX, TACKLE, SPLASH, COUNTER, atk=100), slow(CHANSEY, BIDE, spd=400), "m1 m0 m2", "m0 m0 m0", turns=3,
               rules=KEPT, **ROLLS_2),
        times_fell(1), {"yes_doubled": 2, "no": 1}),
    # turn 2: b is paralyzed, and the damage left is that of a's own Tackle
    "counter.on_own_damage": (
        battle(slow(SNORLAX, TACKLE, COUNTER, spd=300, atk=100), fast(CHANSEY, TACKLE, atk=50, spd=1600, status=PARALYZED),
               "m0 m1", "m0 m0", turns=2, rules=KEPT, Battle_Random_at_Battle_CheckMonCanAct="255,0"),
        times_fell(1), {"yes": 2, "no": 1}),
    "counter.ai_scan_clobbers_move": (scan(), scanned, {"the_last_move_the_com_looked": (0, False),
                                                        "the_last_move_the_foe_really": (35, True),
                                                        "irrelevant_counter_fails_if_the_foe": (35, False)}),
    "seed.fraction": (seed(), lambda s: 400 - on_next(1, 1)(s), {"1_16_of_maximum_hp": 25, "1_8_of_maximum_hp": 50}),
    # poison 25 and 50, then Leech Seed's 25 at three times or once
    "seed.toxic_interaction": (seed_toxic(), lambda s: 400 - on_next(2, 1)(s),
                               {"yes_it_uses_the_counter": 150, "no_leech_seed_always_drains": 100}),
    "seed.cleared_by": (battle(fast(MEWTWO, LEECH_SEED, HAZE), slow(SNORLAX, SPLASH), "m0 m1", "m0 m0", turns=2),
                        flag(b("unk_4D"), SEEDED),
                        {"haze_removes_leech_seed_from_both": False, "haze_leaves_leech_seed_in_place": True}),
    # the seeder gets the drain of the third Toxic step, or of the second
    "seed.rounding_and_order": (seed_toxic(), on_next(2, 0), {"poison_or_burn_first_then_leech": 175, "leech_seed_first_then_poison": 150}),
    # the second strike is a critical hit
    "multi.damage_same": (battle(fast(SNORLAX, DOUBLE_KICK, atk=100), slow(SNORLAX, SPLASH, **{"def": 100}),
                                 Battle_Random_at_Battle_CheckCriticalHit="255,0"),
                          lambda s: lost(s, 1),
                          {"yes_one_damage_value_for_all": 108, "no_critical_hit_and_random_factor": 156}),
    # 12 a strike
    "multi.distribution": (battle(fast(SNORLAX, DOUBLE_SLAP, atk=50), slow(SNORLAX, SPLASH, **{"def": 100}), **ODDS),
                           lambda s: lost(s, 1), {"2_or_3_hits_37_5_each": 60, "2_or_3_hits_35_each": 36}),
    "multi.effect_only_last": (twineedle("255,0"), poisoned_b, {"once_per_move_applied_after": False, "on_each_strike": True}),
    # the first strike breaks the Substitute
    "multi.twineedle_sub_break": (
        battle(slow(SNORLAX, TWINEEDLE, spd=400, atk=250), fast(CHANSEY, SUBSTITUTE, maxhp=400, hp=400, **{"def": 40}),
               Battle_Random_at_BattleEffect_Poison=0),
        poisoned_b, {"no": False, "yes_with_the_strike_after": True}),
    "multi.count_includes_ko": (
        battle(fast(SNORLAX, DOUBLE_SLAP, atk=100), [slow(SNORLAX, SPLASH, hp=30, **{"def": 100}),
                                                     slow(SNORLAX, SPLASH, hp=30, **{"def": 100})],
               "m0 m0", "s1 m0", turns=2, Battle_Random_at_BattleEffect_MultiHit="0,3,3"),
        lambda s: (said("2 time")(s), sum("time" in t for e in s["all"] for t in texts(e))),
        {"no_never": (False, 0), "only_if_the_last_planned_strike": (True, 1), "yes_with_the_real_number": (True, 2)}),
    "rage.lock": (battle(fast(SNORLAX, RAGE, SPLASH, atk=100), slow(SNORLAX, SPLASH), "m0 m1", "m0 m0", turns=2), times_fell(1),
                  {"locked": 2, "free": 1}),
    # turn 1: a rages, b's Spore. Turn 2: b hits the sleeping a
    "rage.ends": (
        battle(fast(SNORLAX, RAGE), slow(SNORLAX, SPORE, TACKLE, atk=50), "m0 m0", "m0 m1", turns=2,
               rules="rage.lock=free rage.boost_from_sub_or_status=no_only_hits_on_the_pokemon",
               Battle_Random_at_BattleEffect_Sleep=3).also(
            # a paralyzed, chooses Splash, cannot move
            battle(fast(SNORLAX, RAGE, SPLASH), slow(SNORLAX, THUNDER_WAVE, TACKLE, atk=50), "m0 m1", "m0 m1", turns=2,
                   rules="rage.lock=free rage.boost_from_sub_or_status=no_only_hits_on_the_pokemon",
                   Battle_Random_at_Battle_CheckMonCanAct=0)),
        lambda s: (stage(s), stage(s["also"][0])), {"when_another_move_is_chosen": (8, 7), "at_its_next_turn": (7, 7)}),
    # turn 1: 27. Turn 2: 40 with one stage, or 27 twice
    "rage.attack_boost_condition": (rage(TACKLE, turns=2), lambda s: (stage(s), falls(s, 1)[-1]),
                                    {"1_attack_stage_for_each_hit": (9, 40), "rages_damage_is_multiplied_by_1": (7, 54)}),
    # turn 2: b's Tackle hits a's Substitute
    "rage.boost_from_sub_or_status": (
        battle(fast(SNORLAX, SUBSTITUTE, RAGE), slow(SNORLAX, SPLASH, TACKLE, atk=50), "m0 m1", "m0 m1", turns=2),
        stage, {"yes": 8, "no_only_hits_on_the_pokemon": 7}),
    "rage.power_after_confusion": (rage_confused(), lambda s: falls(s, 1)[-1],
                                   {"no_it_has_40_power_from": 52, "yes_always_20_power": 27}),
    "rage.stat_raise_side_effects": (
        Battle(mon(SNORLAX, RAGE, atk=200, status=BURNED, **FAST, **BIG), mon(SNORLAX, TACKLE, atk=160, status=BURNED, **BIG),
               "m0", "m0", rules="stat.stage_recalc_reapplies_status/burn=swords_dance_removes_it_stat_moves"),
        lambda s: (s["0.rt.atk"], s["1.rt.atk"]),
        {"the_attackers_status_cuts": (300, 40), "the_raging_pokemons_own_cuts": (300, 80), "none": (150, 80)}),
    "rage.disable_miss_builds": (rage(DISABLE, Battle_RandomAccuracy="0,255,255,255"), stage,
                                 {"yes_even_if_disable_misses": 8, "no": 7}),
    "rage.boost_on_failed_explosion": (
        battle(fast(SNORLAX, RAGE), [slow(SNORLAX, EXPLOSION), idle], Battle_RandomAccuracy="0,255,255,255"), stage,
        {"yes": 8, "no": 7}),
    # b's Tackle on each of three turns, the release would be on the third
    "bide.duration": (battle(slow(SNORLAX, BIDE), fast(CHANSEY, TACKLE, atk=100), "m0 m0 m0", "m0 m0 m0", turns=3, **ROLLS_3),
                      b_hurt, {"released_on_the_3rd_or_4th": False, "always_released_on_the_3rd_turn": True}),
    "bide.accuracy_type/accuracy": (
        battle(slow(SNORLAX, BIDE), fast(CHANSEY, TACKLE, atk=100), "m0 m0 m0", "m0 m0 m0", turns=3,
               Battle_RandomAccuracy="0,0,0,255,255,255", **ROLLS_2),
        b_hurt, {"it_never_misses": True, "it_rolls_for_accuracy_like": False}),
    "bide.accuracy_type/ghost": (
        battle(slow(SNORLAX, BIDE), fast(GENGAR, TACKLE, atk=100), "m0 m0 m0", "m0 m0 m0", turns=3, **ROLLS_2), b_hurt,
        {"yes_type_is_ignored": True, "no_ghosts_are_immune": False}),
    # one Tackle, stored twice or once, and let go doubled
    "bide.damage_accounting/no_new_damage": (bide_one_hit(), bide_ratio, {"the_last_damage_again": 4, "nothing": 2}),
    "bide.priority": (battle(slow(SNORLAX, BIDE), fast(CHANSEY, TACKLE, atk=100)),
                      lambda s: s["all"][0]["0.rt.hp"] < 900, {"no_normal_priority": True, "yes_priority_1": False}),
    "bide.switch_or_status_interrupt": (
        battle([slow(SNORLAX, BIDE), idle], fast(CHANSEY, SPLASH), "m0 s1", "m0 m0", turns=2, **ROLLS_3),
        a("species"), {"yes_but_it_cannot_choose_another": CHANSEY, "no_it_is_locked_in": SNORLAX}),
    "bide.interrupted_by": (
        battle(slow(SNORLAX, BIDE), fast(CHANSEY, SPLASH, SPORE), "m0 m0", "m0 m1", turns=2,
               Battle_Random_at_BattleEffect_Sleep=7, **ROLLS_3),
        flag(a("unk_4C"), BIDING),
        {"full_paralysis_or_a_confusion_self": True, "any_lost_turn_including_sleep_freeze": False}),
    # b is confused and hurts itself every turn, never a: only the last damage can fill the Bide
    "bide.damage_accounting/source": (
        battle(fast(SNORLAX, SUPERSONIC, BIDE), slow(SNORLAX, SPLASH), "m0 m1 m1 m1", "m0 m0 m0 m0", turns=4,
               Battle_Random_at_BattleEffect_Confuse=3, **ROLLS_2),
        times_fell(1), {"the_last_damage_dealt_in_battle": 5, "only_damage_from_attacks_it_received": 4}),
    # 553 stored: 41 of it below 256, and twice what is left comes out
    "bide.faint_clears_high_byte": (bide_after_faint(), lambda s: lost(s, 1),
                                    {"reset_but_the_player_keeps": 82, "reset_to_0_for_either_side": 0, "kept_in_full": 1106}),
    "bide.counts_opponent_drain_halved": (
        battle(slow(SNORLAX, BIDE), fast(SNORLAX, ABSORB, SPLASH, spc=250), "m0 m0 m0", "m1 m0 m1", turns=3,
               rules="bide.damage_accounting/no_new_damage=nothing", **ROLLS_2),
        lambda s: lost(s, 1) >= 2 * lost(s, 0), {"half_of_it": False, "all_of_it": True}),
    "bide.garbage_register_bug": (alarm(), b("unk_54"), {"yes_bide_total_32896_status_byte": 32896,
                                                         "yes_bide_total_65535_status_byte": 65535, "no": 0}),
    # level 100 against 90: an accuracy byte of 76, 96 or 102, and a roll of 100
    "ohko.accuracy": (ohko(b=slow(SNORLAX, SPLASH, level=90), Battle_RandomAccuracy=100),
                      lambda s: (int(s["0.rt.moveCache"][6:8], 16), b_fainted(s)),
                      {"30_76_in_256_whatever": (76, False), "76_2_per_level_of_advantage": (96, False),
                       "30_1_per_level_of_advantage": (102, True)}),
    # slower, but of a higher level
    "ohko.condition": (ohko(a=slow(SNORLAX, GUILLOTINE), b=fast(SNORLAX, SPLASH, level=90)), b_fainted,
                       {"when_the_user_is_slower_than": False, "when_the_targets_level_is_higher": True}),
    "ohko.damage_after_type": (
        battle(slow(SNORLAX, SPLASH, GUILLOTINE, spd=500), slow(SNORLAX, SUBSTITUTE, SPLASH, spd=400), "m0 m1", "m0 m1", turns=2),
        lambda s: s["all"][2]["dmg"],
        {"yes_65535_is_modified_in_16": 32766, "no_a_fixed_lethal_amount": 65535}),
    # 129 damage
    "recoil.fraction_take_down_etc/double_edge": (a_hits(DOUBLE_EDGE), lambda s: lost(s, 0),
                                                  {"one_quarter": 32, "one_third_33": 42}),
    # 10 damage: a quarter is 2.5
    "recoil.fraction_take_down_etc/rounding": (a_hits(TAKE_DOWN, a=fast(SNORLAX, TAKE_DOWN, atk=7)), lambda s: lost(s, 0),
                                               {"down_minimum_1": 2, "to_the_nearest_half_up_minimum": 3}),
    "recoil.struggle": (a_hits(STRUGGLE), lambda s: lost(s, 0),
                        {"half_the_damage_dealt": 22, "a_quarter_of_the_damage_dealt": 11,
                         "a_quarter_of_the_users_maximum": 225}),
    # a knockout of 40 HP while b has another, then the last one: 10 of recoil each
    "recoil.ko_timing": (two_knockouts(), lambda s: 900 - s["over"]["0.rt.hp"],
                         {"yes_always": 20, "no_a_knockout_cancels_recoil": 0, "yes_except_on_the_knockout": 10}),
    # the hit would have done 146
    "crash.jump_kick/amount": (a_hits(HI_JUMP_KICK, Battle_RandomAccuracy=255), lambda s: lost(s, 0),
                               {"always_1_hp": 1, "an_eighth_of_the_damage": 18, "half_the_users_maximum_hp": 450,
                                "half_the_damage": 73}),
    "crash.jump_kick/on_immunity": (a_hits(JUMP_KICK, b=slow(GENGAR, SPLASH)), lambda s: lost(s, 0), {"yes": 1, "no": 0}),
    # Double-Edge breaks a Substitute of 100 HP; a's own loss from it
    "recoil.after_sub_uncapped": (behind(DOUBLE_EDGE, sub_maxhp=400), lambda s: 900 - s["all"][-1]["0.rt.hp"],
                                  {"from_the_full_computed_damage_none": 0, "always_1_hp": 1,
                                   "from_the_hp_the_substitute_really": 25}),
    # one HP left to take; a asleep foe for Dream Eater
    "drain.heal_min_one_no_damage": (
        battle(fast(MEWTWO, DREAM_EATER, maxhp=400, hp=100), slow(SNORLAX, SPLASH, hp=1, status=SLEEP)), a("hp"),
        {"1_hp": 101, "1_hp_but_nothing_for_dream": 100}),
    "drain.fraction_and_rounding": (battle(fast(MEWTWO, ABSORB, maxhp=400, hp=100), slow(SNORLAX, SPLASH, hp=5)), a("hp"),
                                    {"half_the_damage_rounded_down": 102, "half_the_damage_rounded": 103}),
    # the third turn: awake already, or still asleep; either way the fourth is the first with a move
    "heal.rest_details": (rest(), lambda s: (s["all"][4]["0.rt.status"] == 0, any(" used " in t for t in texts(s["all"][6]))),
                          {"awake_on_the_second_turn": (True, True), "asleep_for_two_turns_wakes": (False, True)}),
    "heal.amounts": (battle(fast(MEWTWO, RECOVER, maxhp=401, hp=1), idle), a("hp"),
                     {"half_of_maximum_hp_rounded_down": 201, "half_of_maximum_hp_rounded_half": 202}),
}
