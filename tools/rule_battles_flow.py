"""Battles for the rules about the order of a turn, switching, trapping, two-turn moves and rampages
(tools/rule_battles.py)."""
import re

from rule_battle_kit import *  # noqa: F403
from rule_battles_stadium0 import BIG, CONFUSED, SAME_DAMAGE, FREEZE, held, lost

TACKLE, WRAP, THRASH, PETAL_DANCE, FLY, DIG, SKULL_BASH, THUNDER, FISSURE, TOXIC_MOVE = 33, 35, 37, 80, 19, 91, 130, 87, 90, 92
QUICK_ATTACK, SWORDS_DANCE, DISABLE, SUPERSONIC, STOMP, METRONOME, LEECH_SEED = 98, 14, 50, 48, 23, 118, 73
EXPLOSION, TAKE_DOWN, RAGE, EARTHQUAKE, GUST = 153, 36, 99, 89, 16
POISONED, PARALYZED = 0x08, 0x40
SLOW, QUICK = {"spd": 5}, {"spd": 900}

com_leaves = {"BattleAI_RandomBelowInclusive_at_BattleAI_ChooseAction": 0}

splash = mon(CHANSEY, SPLASH, **BIG)


def both(*looks):
    return lambda s: tuple(look(s) for look in looks)


def also(n, look):  # what the n-th further battle shows
    return lambda s: look(s["also"][n])


def hp(side):
    return lambda s: s[f"{side}.rt.hp"]


def species(side):
    return lambda s: s[f"{side}.rt.species"]


def first_in_turn_2(s):  # the side that acts first then
    return s["all"][2]["scene.attacker"]


def turn_2(*looks):  # as the second turn begins
    return lambda s: tuple(look(s["turns"][1]) for look in looks)


def times_hurt(side):
    def count(s):
        values = [s["all"][0][f"{side}.rt.max_hp"]] + [e[f"{side}.rt.hp"] for e in s["all"]]
        return sum(later < earlier for earlier, later in zip(values, values[1:]))

    return count


def said(words):  # some action had a text with these words
    return lambda s: any(words in t for e in s["all"] for t in texts(e))


def winner(s):
    return int(re.findall(r"double knockout, winner (\d)", s["log"])[-1])


def first_switcher(s):
    found = re.findall(r"side (\d) switches first", s["log"])
    return int(found[0]) if found else 0


def two(spd):
    return [mon(CHANSEY, SPLASH, spd=spd, **BIG), mon(SNORLAX, SPLASH, spd=spd, **BIG)]


def damage(move, **more):  # the second turn of a two-turn move, Attack and Defense 100
    return Battle(mon(MEWTWO, move, atk=100, **QUICK), mon(CHANSEY, SPLASH, **{"def": 100, **BIG}), "m0", "m0 m0", turns=2,
                  **SAME_DAMAGE, **more)


def hidden(move, target_move, attacker=CHANSEY, turns=1, **more):  # the faster target flies or digs first
    return Battle(mon(attacker, move, **SLOW, **BIG), mon(SNORLAX, target_move, **QUICK, **BIG), "m0", "m0", turns=turns,
                  **more)


def hidden_hit(move, target_move):  # the same with Attack and Defense 100
    return Battle(mon(CHANSEY, move, atk=100, **SLOW, **BIG), mon(SNORLAX, target_move, **{"def": 100, **QUICK, **BIG}),
                  "m0", "m0", **SAME_DAMAGE)


def wraps(b=splash, acts_a="m0", acts_b="m0", turns=1, rules="", a=None, **rolls):
    a = a or mon(SNORLAX, WRAP, SPLASH, atk=20, **QUICK, **BIG)
    return Battle(a, b, acts_a, acts_b, turns=turns, rules=rules, **rolls)


# The computer switches out although it is recharging, or in Rage. It does so because it is held.
def locked_com(move):
    return wraps([mon(CHANSEY, move, atk=20, **QUICK, **BIG), mon(SNORLAX, SPLASH, **BIG)], "m0 m0", None, turns=2,
                 rules="trap.recharge_clear_needs_hit=no_never", a=mon(SNORLAX, WRAP, atk=5, **SLOW, **BIG),
                 Battle_Random_at_BattleEffect_Trap=3, **com_leaves)


# Rage takes from the computer's wish to switch, so it is badly poisoned first
def raging_com():
    return wraps([mon(CHANSEY, RAGE, atk=20, **QUICK, **BIG), mon(SNORLAX, SPLASH, **BIG)], "m0 m1 m1 m1", None, turns=4,
                 a=mon(SNORLAX, TOXIC_MOVE, WRAP, atk=5, **SLOW, **BIG), Battle_Random_at_BattleEffect_Trap=3, **com_leaves)


def stayed(s):
    return s["1.rt.species"] == CHANSEY


# Turn 1: b's Thrash-proof partner; a rampages, and is flinched on the attack that `flinch` says
def flinched(flinch):
    acts_b = " ".join("m1" if turn == flinch else "m0" for turn in range(1, 5))
    return Battle(mon(SNORLAX, THRASH, SPLASH, atk=20, **SLOW, **BIG), mon(CHANSEY, SPLASH, STOMP, atk=5, **QUICK, **BIG),
                  "m0 m1 m1 m1", acts_b, turns=4, Battle_Random_at_BattleEffect_Flinch=0, Battle_Random_at_BattleEffect_Thrash=0,
                  Battle_Random_at_Battle_CheckMonCanAct=0)


def rampage_after_flinch(s):
    return bool(s["0.rt.unk_4C"] & CONFUSED), times_hurt(1)(s)


BATTLES = {
    # side 1's Explosion takes both
    "order.double_ko": (
        Battle(mon(CATERPIE, SPLASH, level=5, **SLOW), mon(SNORLAX, EXPLOSION, **QUICK), "m0", "m0"), winner,
        {"the_player_loses_in_link_both": 3, "the_explosion_user_loses": 1}),
    # the computer's Chansey leaves; the player's faster Tackle
    "order.switch_priority/com_trainer": (
        Battle(mon(MEWTWO, TACKLE, **QUICK), [mon(CHANSEY, SPLASH, status=FREEZE, **BIG), mon(SNORLAX, SPLASH, **BIG)], "m0", None,
               **com_leaves),
        species(1), {"in_the_coms_place": CHANSEY, "before_all_moves_like_any_other": SNORLAX}),
    # both switch: side 1 the faster (and a roll of 0), then side 0 the faster (and a roll of 1)
    "order.switch_priority/both_switch": (
        Battle(two(10), two(900), "s1 m0", "s1 m0", turns=2, Battle_Random_at_PortRule_FirstSwitcher=0)
        .also(Battle(two(900), two(10), "s1 m0", "s1 m0", turns=2, Battle_Random_at_PortRule_FirstSwitcher=1)),
        both(first_switcher, also(0, first_switcher)),
        {"player_1_first": (0, 0), "random": (0, 1), "the_faster_pokemon_first": (1, 0)}),
    # a poisoned Pokemon comes in: HP lost when the foe has acted, and at the end
    "sw.passive_switch_damage": (
        Battle([splash, mon(SNORLAX, SPLASH, status=POISONED, **BIG)], splash, "s1", "m0"),
        lambda s: (s["all"][0]["0.rt.hp"] < 900, s["0.rt.hp"] < 900),
        {"yes_right_after_its_switch": (True, True), "yes_at_the_end": (False, True), "no_not_on_the_turn": (False, False)}),
    "order.residual_skipped_on_ko": (
        Battle(mon(MEWTWO, TACKLE, status=POISONED, **QUICK), [mon(CATERPIE, SPLASH, level=5), splash], "m0", "m0"),
        lambda s: lost(s, 0) > 0, {"a_knockout_spares_the_attacker": False, "a_knockout_does_not_spare": True}),
    # a knocks itself out with Take Down's recoil before b has moved
    "order.turn_ends_on_faint": (
        Battle([mon(SNORLAX, TAKE_DOWN, hp=1, **QUICK), splash], mon(CHANSEY, SWORDS_DANCE, **BIG), "m0", "m0"),
        b("stage_atk"), {"the_turn_ends_the_other_pokemon": 7, "the_other_pokemon_still_acts": 9}),
    "order.end_of_turn_timing": (
        Battle(mon(MEWTWO, SPLASH, status=POISONED, **QUICK), splash, "m0", "m0"),
        lambda s: (s["all"][1]["0.rt.hp"] < s["0.rt.max_hp"], lost(s, 0) > 0),
        {"right_after_each_pokemons_own_action": (True, True), "at_the_end_of_the_turn": (False, True)}),
    # 10 HP, poison takes 10, the seeded foe gives 40
    "order.residual_order": (
        Battle([mon(SNORLAX, LEECH_SEED, SPLASH, status=POISONED, hp=10, maxhp=160, **QUICK), splash],
               mon(CHANSEY, SPLASH, hp=640, maxhp=640), "m0 m1", "m0 m0", turns=2,
               rules="order.end_of_turn_timing=at_the_end_of_the_turn"),
        turn_2(hp(0), species(0)), {"each_pokemon_poison_or_burn_first": (900, CHANSEY), "leech_seed_for_both_pokemon_first": (40, SNORLAX),
                                    "one_pokemon_at_a_time": (900, CHANSEY)}),
    # the same, and the question is who goes first: the faster b
    "order.end_of_turn_phases": (
        Battle([mon(SNORLAX, LEECH_SEED, SPLASH, status=POISONED, hp=10, maxhp=160, **SLOW), splash],
               mon(CHANSEY, SPLASH, hp=640, maxhp=640, **QUICK), "m0 m1", "m0 m0", turns=2,
               rules="order.end_of_turn_timing=at_the_end_of_the_turn").also(
            # each holds the other, and a faints from it: a hit of 5 for b, and whether a step of 56 follows
            Battle([mon(SNORLAX, WRAP, atk=5, maxhp=900, hp=50, **QUICK), splash], mon(CHANSEY, WRAP, atk=5, **SLOW, **BIG),
                   "m0", "m0", rules="trap.damage=1_16_of_maximum_hp_every trap.immobilizes=moves_normally",
                   Battle_Random_at_BattleEffect_Trap=3)),
        both(turn_2(hp(0), species(0)), also(0, lambda s: s["1.rt.hp"] < 850)),
        {"no_shared_phase": ((900, CHANSEY), True), "leech_seed_poison_burn_trapping_then": ((40, SNORLAX), False)}),
    # 10 HP, poison takes them all; the seeder, 500 HP short, is given 10
    "order.zero_hp_continues": (
        Battle([mon(SNORLAX, SPLASH, status=POISONED, hp=10, maxhp=160, **SLOW), splash],
               mon(CHANSEY, LEECH_SEED, SPLASH, hp=400, maxhp=900, **QUICK), "m0 m0", "m0 m1", turns=2),
        lambda s: s["turns"][1]["1.rt.hp"], {"the_remaining_residual_damage_still_runs": 410, "a_pokemon_at_0_hp_faints": 400}),
    # a's Splash is disabled while it is confused, and a's recharge turn comes with a flinch
    "order.action_block_order": (
        Battle(mon(MEWTWO, HYPER_BEAM, atk=20, **SLOW, **BIG), mon(CHANSEY, SPLASH, STOMP, atk=5, **QUICK, **BIG), "m0",
               "m0 m1", turns=2, rules="fln.clears_recharge=never", Battle_Random_at_BattleEffect_Flinch=0)
        .also(Battle(mon(SNORLAX, SPLASH, **SLOW, **BIG), mon(CHANSEY, SUPERSONIC, DISABLE, **QUICK, **BIG), "m0 m0",
                     "m0 m1", turns=2, Battle_Random_at_Battle_CheckMonCanAct=0, Battle_Random_at_BattleEffect_Confuse=3,
                     Battle_Random_at_BattleEffect_Disable="0,3,3,3")),
        both(said("flinch"), also(0, lambda s: any("confus" in t for t in texts(s["all"][-1])))),
        {"sleep_freeze_held_flinch_recharge_confusion": (True, True), "recharge_sleep_freeze_flinch_confusion": (False, True),
         "recharge_sleep_or_freeze_flinch_disable": (False, False),
         "sleep_freeze_recharge_flinch_disable": (False, False)}),
    # a falls asleep after a Quick Attack and picks Splash; a switches while b picks Quick Attack
    "order.stale_move_priority": (
        Battle(mon(SNORLAX, QUICK_ATTACK, SPLASH, atk=20, **SLOW, **BIG), mon(CHANSEY, SPORE, SPLASH, **QUICK, **BIG),
               "m0 m1", "m0 m1", turns=2, Battle_Random_at_BattleEffect_Sleep=7)
        .also(Battle([splash, mon(SNORLAX, SPLASH, status=POISONED, **SLOW, **BIG)], mon(CHANSEY, QUICK_ATTACK, atk=5, **BIG),
                     "s1", "m0", rules="sw.passive_switch_damage=yes_right_after_its_switch")),
        both(first_in_turn_2, also(0, lambda s: s["all"][0]["0.rt.hp"] < 900 and s["all"][0]["0.rt.status"] == POISONED
                                   and s["all"][0]["0.rt.hp"] < 870)),
        {"the_old_choice_counts_even": (0, False), "the_old_choice_counts_on_sleep": (0, True),
         "only_the_action_really_chosen_this": (1, True)}),
    # The COM wraps: the player "can't move". Poison takes 56 of 900.
    "order.residual_wrong_side": (
        Battle(mon(CHANSEY, SPLASH, status=POISONED, **SLOW, **BIG), mon(SNORLAX, WRAP, status=POISONED, atk=5, **QUICK, **BIG),
               "m0 m0", None, turns=2, Battle_Random_at_BattleEffect_Trap=3),
        both(lambda s: 900 - s["turns"][1]["0.rt.hp"] >= 56, lambda s: (900 - s["turns"][1]["1.rt.hp"]) // 56),
        {"the_com_takes_its_damage": (False, 2), "each_side_takes_its_own_damage": (True, 1)}),
    # the trapper switches out on turn 2: the held side is poisoned twice or three times in three turns
    "order.residual_for_held_pokemon": (
        Battle([mon(SNORLAX, WRAP, atk=5, **QUICK, **BIG), splash], mon(CHANSEY, SPLASH, status=POISONED, **BIG), "m0 s1 m0",
               "m0 m0 m0", turns=3, Battle_Random_at_BattleEffect_Trap=1),
        lambda s: lost(s, 1) // 56, {"damage_is_always_taken_even_after": 3, "damage_is_taken_except": 2}),
    "order.trapped_side_goes_second": (
        wraps(mon(CHANSEY, SPLASH, status=POISONED, **QUICK, **BIG), "m0 m1", "m0 m0", turns=2,
              a=mon(SNORLAX, WRAP, SPLASH, atk=5, **SLOW, **BIG), Battle_Random_at_BattleEffect_Trap=1),
        first_in_turn_2, {"normal_speed_order": 1, "the_trapper_always_goes_first": 0}),
    # Struggle's recoil is not needed: Disable on a's only move with PP, the other has a PP Up and no PP
    "order.forced_struggle": (
        Battle([mon(SNORLAX, SPLASH, TACKLE, p2=64, **SLOW, **BIG), splash], mon(CHANSEY, DISABLE, SPLASH, **QUICK, **BIG),
               "m0 m1 s1", "m0 m1", turns=2, Battle_Random_at_BattleEffect_Disable="0,3,3,3"),
        both(lambda s: s["all"][2]["0.rt.species"], said("struggle")),
        {"when_no_usable_move_has_pp": (CHANSEY, False), "when_no_move_that_is_not": (SNORLAX, True),
         "when_no_move_has_pp": (SNORLAX, False)}),
    "sw.can_switch_while_charging/com": (
        locked_com(HYPER_BEAM).also(raging_com()), both(stayed, also(0, stayed)),
        {"yes_trainers_ignore_every_lock": (False, False), "not_in_rage_thrash_bide": (False, True),
         "not_in_a_recharge_thrash_charge": (True, False), "the_opponent_follows_the_players_rules": (True, True)}),
    # and b, who may not switch, uses Substitute on turn 2, which ends the hold: who is in then
    "trap.immobilizes": (
        wraps(mon(CHANSEY, SWORDS_DANCE, **BIG)).also(
            wraps([mon(CHANSEY, SPLASH, SUBSTITUTE, **SLOW, **BIG), mon(SNORLAX, SPLASH, **BIG)], "m0 m1 m1", "m0 m1 s1", turns=3,
                  rules="trap.damage=1_16_of_maximum_hp_every trap.can_switch=target_may_not",
                  Battle_Random_at_BattleEffect_Trap=3)),
        both(b("stage_atk"), also(0, species(1))), {"cannot_move": (7, CHANSEY), "moves_normally": (9, SNORLAX)}),
    # how often b is hurt in six turns: a switches to Splash once it may
    "trap.duration": (
        wraps(acts_a="m0 m1 m1 m1 m1 m1", acts_b="m0 " * 6, turns=6, Battle_Random_at_BattleEffect_Trap=1,
              Battle_Random_at_PortRule_TrapStarts=0),
        times_hurt(1), {"2_5_turns_mostly_2": 3, "2_5_turns_of_damage_all": 2, "4_or_5_turns_of_damage": 4}),
    # 800 HP: after the first turn, nothing more, 50 or 100
    "trap.damage": (
        wraps(mon(CHANSEY, SPLASH, hp=800, maxhp=800), a=mon(SNORLAX, WRAP, atk=5, **QUICK), Battle_Random_at_BattleEffect_Trap=0,
              Battle_Random_at_PortRule_TrapStarts=0),
        lambda s: lost(s, 1) // 50,
        {"the_first_hits_damage_every_turn": 0, "1_16_of_maximum_hp_every": 1, "1_8_of_maximum_hp_every": 2}),
    # the held side tries to switch; in the further battle it is a Ghost
    "trap.can_switch": (
        wraps([splash, mon(SNORLAX, SPLASH, **BIG)], "m0 m0", "m0 s1", turns=2, Battle_Random_at_BattleEffect_Trap=1)
        .also(wraps([mon(GENGAR, SPLASH, **BIG), mon(SNORLAX, SPLASH, **BIG)], "m0 m0", "m0 s1", turns=2,
                    rules="type.immunity_applies_to_trapping=held", Battle_Random_at_BattleEffect_Trap=1)),
        both(species(1), also(0, species(1))),
        {"both_may_switch": (SNORLAX, SNORLAX), "target_may_not": (CHANSEY, GENGAR),
         "target_may_not_unless_ghost": (CHANSEY, SNORLAX)}),
    # a player's trapper and a computer that switches; then the computer's trapper and a player who switches
    "trap.on_target_switch": (
        held(mon(SNORLAX, WRAP, SPLASH, atk=60, **FAST), "m0 m0 m1")
        .also(Battle([splash, mon(SNORLAX, SPLASH, **BIG)], mon(SNORLAX, WRAP, atk=60, **QUICK, **BIG), "m0 s1", None, turns=1,
                     rules="trap.can_switch=both_may_switch", Battle_Random_at_BattleEffect_Trap=3)),
        both(b_hurt, also(0, lambda s: any(e["0.rt.species"] == SNORLAX and e["0.rt.hp"] < 900 for e in s["all"]))),
        {"a_players_pokemon_repeats_the_move": (True, True), "it_loses_its_action_repeats_if": (True, False),
         "it_always_loses_its_action": (False, False), "a_players_pokemon_loses_its_turn": (False, True)}),
    # the trapper is fully paralyzed on turn 2: does it still hold on turn 3?
    "trap.paralysis_interrupt": (
        wraps(acts_a="m0 m1 m1", acts_b="m0 m0 m0", turns=3, a=mon(SNORLAX, WRAP, SPLASH, atk=5, status=PARALYZED, **QUICK, **BIG),
              Battle_Random_at_BattleEffect_Trap=3, Battle_Random_at_Battle_CheckMonCanAct="255,0,255"),
        said("continues"), {"full_paralysis_or_a_confusion_self": False, "no_the_trap_continues_whatever_happens": True}),
    # the trapper is fully paralyzed before the held side's turn comes
    "trap.freed_midturn_acts": (
        wraps(mon(CHANSEY, SWORDS_DANCE, **BIG), "m0 m1", "m0 m0", turns=2,
              a=mon(SNORLAX, WRAP, SPLASH, atk=5, status=PARALYZED, **QUICK, **BIG), Battle_Random_at_BattleEffect_Trap=3,
              Battle_Random_at_Battle_CheckMonCanAct="255,0"),
        b("stage_atk"), {"yes_with_the_move_it_had": 9, "no_it_still_loses_that_turn": 7}),
    # b, slower, is locked into Thrash when a's Wrap of two turns takes hold: what a lost on Wrap's last turn
    "trap.ends": (
        Battle(mon(SNORLAX, SPLASH, WRAP, atk=5, **QUICK, **BIG), mon(CHANSEY, THRASH, atk=20, **SLOW, **BIG), "m0 m1 m1",
               "m0 m0 m0", turns=3, Battle_Random_at_BattleEffect_Trap=0, Battle_Random_at_BattleEffect_Thrash=1),
        lambda s: times_hurt(0)(s), {"at_the_end_of_that_turn": 1, "right_after_its_last_hit": 2}),
    # the held side's old Quick Attack
    "trap.trapped_side_selected_move": (
        wraps(mon(CHANSEY, QUICK_ATTACK, atk=5, **SLOW, **BIG), "m0 m1", "m0 m0", turns=2,
              rules="order.trapped_side_goes_second=normal_speed_order", a=mon(SNORLAX, WRAP, SPLASH, atk=5, **QUICK, **BIG),
              Battle_Random_at_BattleEffect_Trap=3),
        first_in_turn_2, {"its_previous_move_stays_selected": 1, "none_it_is_marked_as_unable": 0}),
    # 42 * power / 50 + 2, with Attack and Defense equal
    "charge.dig_fly_power_acc/dig": (damage(DIG), lambda s: lost(s, 1),
                                     {"100_power": 86, "60_power": 52, "80_power": 69}),
    "charge.dig_fly_power_acc/fly": (damage(FLY), lambda s: lost(s, 1), {"70_power": 60, "90_power": 77}),
    "charge.skull_bash/power": (damage(SKULL_BASH), lambda s: lost(s, 1), {"100_power": 86, "130_power": 111}),
    "charge.skull_bash/defense_boost": (
        Battle(mon(MEWTWO, SKULL_BASH), splash, "m0", "m0"), a("stage_def"),
        {"no_defense_boost": 7, "1_defense_on_the_charge_turn": 8}),
    # Metronome calls Fly; Disable had taken Fly, so the release fails. Then b's Tackle.
    "charge.disable_midcharge/charge": (
        Battle(mon(MEWTWO, METRONOME, FLY, **SLOW, **BIG), mon(CHANSEY, DISABLE, SPLASH, TACKLE, atk=20, **QUICK, **BIG),
               "m0 m0", "m0 m1 m2", turns=3, Battle_Random_at_BattleEffect_Disable="1,3,3,3",
               Battle_Random_at_Battle_Effect_Metronome=FLY),
        lambda s: lost(s, 0) > 0, {"turn_lost_charge_ends": False, "turn_lost_charge_and_invulnerability_both": True}),
    # flinched on the second turn of Skull Bash; the third turn's choice is Splash
    "charge.interrupted_by": (
        Battle(mon(MEWTWO, SKULL_BASH, SPLASH, **SLOW, **BIG), mon(CHANSEY, SPLASH, STOMP, atk=5, **QUICK, **BIG), "m0 m1",
               "m0 m1 m0", turns=3, Battle_Random_at_BattleEffect_Flinch=0),
        b_hurt, {"full_paralysis_confusion_self_hit": True, "any_lost_turn_including_sleep_freeze": False}),
    "charge.toxic_hits_dig_fly/thunder": (hidden(THUNDER, FLY), b_hurt,
                                          {"no_it_misses": False, "yes_with_normal_damage": True}),
    # 42 * power / 50 + 2 with equal stats, twice; Gust is a Normal move here, like its user
    "charge.toxic_hits_dig_fly/earthquake": (hidden_hit(EARTHQUAKE, DIG), lambda s: lost(s, 1),
                                             {"no_it_misses": 0, "yes_with_double_damage": 172}),
    "charge.toxic_hits_dig_fly/gust": (hidden_hit(GUST, FLY), lambda s: lost(s, 1),
                                       {"no_it_misses": 0, "yes_with_double_damage": 104}),
    # a is the faster, so it has to wait a turn for b to be underground
    "charge.toxic_hits_dig_fly/fissure": (
        Battle(mon(CHANSEY, FISSURE, SPLASH, **QUICK), mon(SNORLAX, DIG, **SLOW, **BIG), "m1 m0", "m0 m0", turns=2),
        lambda s: s["1.rt.hp"] == 0, {"no_it_misses": False, "yes": True}),
    "charge.toxic_hits_dig_fly/toxic": (hidden(TOXIC_MOVE, FLY, attacker=GENGAR), lambda s: s["1.rt.status"] != 0,
                                        {"no_it_misses": False, "yes_if_the_user": True}),
    "rampage.duration": (
        Battle(mon(SNORLAX, THRASH, SPLASH, atk=20), splash, "m0 m1 m1 m1", "m0 " * 4, turns=4,
               Battle_Random_at_BattleEffect_Thrash=0, Battle_Random_at_Battle_CheckMonCanAct=0),
        times_hurt(1), {"3_4_turns": 3, "2_3_turns": 2}),
    # the highest counter that shows once Thrash has ended, on a roll of 3
    "rampage.confusion/length": (
        Battle(mon(SNORLAX, THRASH, SPLASH, atk=20), splash, "m0 m1 m1 m1", "m0 " * 4, turns=4,
               Battle_Random_at_BattleEffect_Thrash=0, Battle_Random_at_Battle_CheckMonCanAct=3),
        lambda s: max(e["0.rt.unk_50"] for e in s["all"]), {"counter_2_5": 5, "counter_2_3": 3}),
    # confused on turn 1 with a counter of 5, which is 3 when Thrash of three turns ends; or it is rolled again, 2
    "rampage.confused_overwrites": (
        Battle(mon(SNORLAX, THRASH, SPLASH, atk=20, **QUICK, **BIG), mon(CHANSEY, SUPERSONIC, SPLASH, **SLOW, **BIG),
               "m0 m1 m1", "m0 m1 m1", turns=3, Battle_Random_at_BattleEffect_Thrash=0,
               Battle_Random_at_Battle_CheckMonCanAct="0,0,252", Battle_Random_at_BattleEffect_Confuse=3),
        a("unk_50"), {"yes_the_confusion_counter_is_rolled": 2, "no_the_old_confusion_keeps": 3}),
    # flinched on its last attack: (confused, attacks) after four turns
    "rampage.interrupt/lost_turn": (
        flinched(3), rampage_after_flinch,
        {"full_paralysis_or_a_self_hit": (True, 3), "any_lost_turn_ends_it": (False, 2),
         "any_lost_turn_ends_it_the_last_still_confuses": (True, 2)}),
    "rampage.interrupt/miss": (
        Battle(mon(SNORLAX, THRASH, SPLASH, atk=20), splash, "m0 m1 m1", "m0 " * 3, turns=3,
               Battle_Random_at_BattleEffect_Thrash=0, Battle_RandomAccuracy="0,255,255,0"),
        times_hurt(1), {"no_it_goes_on": 2, "yes": 1,
                        "only_an_immune_target": 2}),
    "rampage.name_shown": (
        Battle(mon(SNORLAX, PETAL_DANCE, atk=20), splash, "m0", "m0 m0", turns=2), a("last_move"),
        {"thrash": THRASH, "petal_dance": PETAL_DANCE}),
}
