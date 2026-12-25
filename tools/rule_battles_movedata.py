"""Battles for the rules about single moves (tools/rule_battles.py)."""
import json

from rule_battle_kit import *  # noqa: F403

# The move's numbers as the engine loads them (moveCache: effect, power, type, accuracy, PP), and the PP left after one
# use. Each row: the move, then this game's number and the other games'.
POWER = {
    "blizzard": (59, "120", "110"), "bubble": (145, "20", "40"), "crabhammer": (152, "90", "100"),
    "double_edge": (38, "100", "120"), "explosion": (153, "170", "250"), "fire_blast": (126, "120", "110"),
    "fire_spin": (83, "15", "35"), "flamethrower": (53, "95", "90"), "high_jump_kick": (136, "85", "130"),
    "hydro_pump": (56, "120", "110"), "ice_beam": (58, "95", "90"), "jump_kick": (26, "70", "100"),
    "leech_life": (141, "20", "80"), "lick": (122, "20", "30"), "petal_dance": (80, "70", "120"),
    "pin_missile": (42, "14", "25"), "self_destruct": (120, "130", "200"), "smog": (123, "20", "30"),
    "surf": (57, "95", "90"), "tackle": (33, "35", "40"), "thrash": (37, "90", "120"), "thunder": (87, "120", "110"),
    "thunderbolt": (85, "95", "90"), "vine_whip": (22, "35", "45"), "wing_attack": (17, "35", "60"),
}
# percent; the engine counts in 255ths, rounded down
ACCURACY = {
    "bind": (20, "75", "85"), "blizzard": (59, "90", "70"), "clamp": (128, "75", "85"), "crabhammer": (152, "85", "90"),
    "fire_spin": (83, "70", "85"), "glare": (137, "75", "100"), "low_kick": (67, "90", "100"),
    "pin_missile": (42, "85", "95"), "poison_gas": (139, "55", "90"), "psywave": (149, "80", "100"),
    "razor_wind": (13, "75", "100"), "rock_throw": (88, "65", "90"), "tackle": (33, "95", "100"),
    "wrap": (35, "85", "90"),
}
PP = {
    "absorb": (71, 20, 25), "acid_armor": (151, 40, 20), "barrier": (112, 30, 20), "clamp": (128, 10, 15),
    "growth": (74, 40, 20), "high_jump_kick": (136, 20, 10), "jump_kick": (26, 25, 10), "leech_life": (141, 15, 10),
    "mega_drain": (72, 10, 15), "minimize": (107, 20, 10), "petal_dance": (80, 20, 10), "recover": (105, 20, 5),
    "rest": (156, 10, 5), "skull_bash": (130, 15, 10), "soft_boiled": (135, 10, 5), "submission": (66, 25, 20),
    "swords_dance": (14, 30, 20), "thrash": (37, 20, 10), "vine_whip": (22, 10, 25),
}
BIG = {"hp": 700, "maxhp": 700}


def loaded(byte):
    return lambda s: int(s["0.rt.moveCache"][2 * byte:2 * byte + 2], 16)


def used(move, **fields):
    return Battle(mon(MEWTWO, move, **fields), mon(SNORLAX, SPLASH, **BIG), "m0", "m0")


BATTLES = {}
for name, (move, own, other) in POWER.items():
    BATTLES[f"movedata.{name}/power"] = (used(move), loaded(1), {f"{p}_power": int(p) for p in (own, other)})
for name, (move, own, other) in ACCURACY.items():
    BATTLES[f"movedata.{name}/accuracy"] = (used(move), loaded(3),
                                            {f"{p}_accuracy": int(p) * 255 // 100 for p in (own, other)})
for name, (move, own, other) in PP.items():
    BATTLES[f"movedata.{name}/pp"] = (used(move), a("pp1"), {f"{n}_pp": n - 1 for n in (own, other)})
# three PP Ups: 20 + 3 * 4, or 25 + 3 * 5
BATTLES["movedata.absorb/pp"] = (used(71, p1=0xC0 | 32), lambda s: s["0.rt.pp1"] & 0x3F, {"20_pp": 31, "25_pp": 39})
# Skull Bash and Razor Wind spend their PP on the second turn
BATTLES["movedata.skull_bash/pp"] = (Battle(mon(MEWTWO, 130), mon(SNORLAX, SPLASH, **BIG), "m0 m0", "m0 m0", turns=2),
                                     a("pp1"), {"15_pp": 14, "10_pp": 9})
# The damage shows that the power is the new one: 42 * 35 * 100 / 100 / 50 + 2 = 31, and with 60 power 52; a fifth more
# or less by the random factor
BATTLES["movedata.wing_attack/power"] = (
    Battle(mon(MEWTWO, 17, atk=100), mon(SNORLAX, SPLASH, **{"def": 100}, **BIG), "m0", "m0"),
    lambda s: (loaded(1)(s), 700 - s["1.rt.hp"] > 40), {"35_power": (35, False), "60_power": (60, True)})

# Counter (68) returns damage only against a move with stored power
for rule, ko, options in (("move.guillotine_power_zero", 12,
                           {"1_for_all_three": 1, "0_for_guillotine_1": 0, "0_for_all_three": 0}),):
    BATTLES[rule] = (used(ko), loaded(1), options)

# Only the number can be seen: Whirlwind rolls for nothing until it forces a switch (sm.roar_whirlwind)
BATTLES["movedata.whirlwind/accuracy"] = (used(18), loaded(3),
                                          {"85_accuracy": 216, "100_accuracy": 255, "never_misses": 255})

# Attack 300, Special 20: only a physical move hurts the target by more than 35
SPECIAL = {"acid": 51, "clamp": 128, "crabhammer": 152, "fire_punch": 7, "gust": 16, "ice_punch": 8, "razor_leaf": 75,
           "razor_wind": 13, "sludge": 124, "smog": 123, "swift": 129, "thunder_punch": 9, "tri_attack": 161,
           "vine_whip": 22, "waterfall": 127}
for name, move in SPECIAL.items():
    turns = 2 if name == "razor_wind" else 1
    BATTLES[f"move.hyper_beam_split_users/{name}"] = (
        Battle(mon(MEWTWO, move, atk=300, spc=20), mon(SNORLAX, SPLASH, **{"def": 100, "spc": 100}, **BIG),
               " ".join(["m0"] * turns), " ".join(["m0"] * turns), turns=turns,
               rules="type.physical_special_split=by_move"),
        lambda s: 700 - s["1.rt.hp"] > 35, {"physical": True, "special": False})

# Until the two categories can be chosen (rules.json type.physical_special_split), these battles can not run
CATEGORY_CHOICE = any(
    r["id"] == "type.physical_special_split" and all(o.get("works") for o in r["options"])
    for r in json.loads((ROOT / "src/port/rules/rules.json").read_text(encoding="utf-8"))["rules"])
NO_BATTLE = {} if CATEGORY_CHOICE else {
    f"move.hyper_beam_split_users/{name}": "needs type.physical_special_split=by_move" for name in SPECIAL}

MINIMIZE, DOUBLE_TEAM_, STOMP, BODY_SLAM, TACKLE, MIRROR_MOVE, METRONOME, BIDE = 107, 104, 23, 34, 33, 119, 118, 117
STOMPED = {"Battle_Random_at_BattleEffect_Flinch": 255, "Battle_Random_at_BattleEffect_SecondaryStatusChance": 255}


def lost(s):
    return s["1.rt.max_hp"] - s["1.rt.hp"]


def hits(s):
    """what each action that hurt b took from it"""
    hp = [BIG["hp"]] + [e["1.rt.hp"] for e in s["all"]]
    return [before - after for before, after in zip(hp, hp[1:]) if before > after]


def minimized_target(move, roll):
    return Battle(mon(MEWTWO, SPLASH, move, atk=100, spd=10), mon(SNORLAX, MINIMIZE, SPLASH, **{"def": 100}, **BIG, **FAST),
                  "m0 m1", "m0 m1", turns=2, Battle_RandomAccuracy=roll, **STOMPED)


# Chansey's evasion goes to +6 before it uses Minimize, then a second one comes and uses it
MINIMIZE_TWICE = Battle(
    mon(SNORLAX, SPLASH, STOMP, atk=300, spd=10),
    [mon(CHANSEY, DOUBLE_TEAM_, MINIMIZE, SPLASH, **{"def": 100}, **BIG, **FAST),
     mon(CHANSEY, MINIMIZE, SPLASH, **{"def": 100}, **BIG, **FAST)],
    "m0 m0 m0 m0 m0 m0 m1 m0 m1", "m0 m0 m0 m0 m0 m0 m1 s1 m0", turns=9, **STOMPED)


def doubled_stomps(s):
    """whether the Stomp at +6, and the one after a Minimize that worked, hit twice as hard"""
    first, second = hits(s)
    return first > 300, second > 300


BATTLES.update({
    # 255 of 255 and one evasion stage leave 170: a roll of 200 misses
    "move.stomp_minimize/stomp_accuracy": (minimized_target(STOMP, 200), lambda s: lost(s) > 0,
                                           {"normal_accuracy_check": False, "never_misses": True}),
    # Attack 300: Stomp does about 390 ÷ 2, or twice that
    "move.stomp_minimize/stomp_damage": (MINIMIZE_TWICE, doubled_stomps,
                                         {"no_bonus": (False, False),
                                          "double_once_minimize_has_raised_evasion": (False, True),
                                          "double_once_minimize_has_been_used": (True, True)}),
    # Body Slam, 85 power and 100 Attack: about 70, or twice that and past the evasion
    "move.stomp_minimize/body_slam": (minimized_target(BODY_SLAM, 200), lambda s: lost(s) > 100,
                                      {"no_advantage": False, "double_damage_and_never_misses": True}),
    "move.struggle": (Battle(mon(MEWTWO, 165), evasive, "m0", "m0", Battle_RandomAccuracy=200), b_hurt,
                      {"rolls_accuracy": False, "never_misses": True}),
    # Metronome calls Tackle, then the other side uses Mirror Move
    "move.called_move_leaves_no_last_move": (
        Battle(mon(MEWTWO, METRONOME, **FAST), mon(SNORLAX, MIRROR_MOVE, atk=50), "m0", "m0",
               Battle_Random_at_Battle_Effect_Metronome=TACKLE),
        lambda s: (s["0.rt.unk_58"], s["0.rt.hp"] < s["0.rt.max_hp"]),
        {"the_move_that_was_called": (TACKLE, True), "no_move_at_all": (0, False),
         "metronome_or_mirror_move_itself": (METRONOME, False)}),
    # Tackle, then asleep, then Mirror Move against the sleeper
    "move.blocked_turn_clears_last_move": (
        Battle(mon(MEWTWO, SPLASH, SPORE, MIRROR_MOVE, **FAST), mon(SNORLAX, TACKLE, atk=50, **BIG),
               "m0 m1 m2", "m0 m0 m0", turns=3, Battle_Random_at_BattleEffect_Sleep=7),
        b_hurt, {"forgotten_on_sleeping_and_frozen_turns": False, "always_kept": True}),
    # both of the foe's hits go into the Substitute
    "move.bide_overkill": (
        Battle(mon(SNORLAX, SUBSTITUTE, BIDE, hp=900, maxhp=900, **FAST), mon(CHANSEY, SPLASH, TACKLE, atk=40, **BIG),
               "m0 m1 m1 m1", "m0 m1 m1 m0", turns=4, Battle_Random_at_BattleEffect_Bide=0),
        b_hurt, {"yes_the_full_damage_counts": True, "no_only_hits_on_the_pokemon": False}),
    # the crash of the missed kick takes 1 HP, and Counter returns 2
    "move.crash_then_counter": (
        Battle(mon(SNORLAX, 68), mon(CHANSEY, 26, **FAST, **BIG), "m0", "m0", Battle_RandomAccuracy="255,255,0"),
        lost, {"yes": 3, "no": 1}),
    # Pikachu weighs 6 kg, Snorlax 460: about 18 and 100 damage with 20 and 120 power, 44 with 50
    "move.low_kick": (
        Battle(mon(MEWTWO, SPLASH, 67, atk=100, **FAST),
               [mon(25, SPLASH, **{"def": 100}, **BIG), mon(SNORLAX, SPLASH, **{"def": 100}, **BIG)],
               "m1 m1", "m0 s1", turns=2),
        lambda s: (BIG["hp"] - s["all"][0]["1.rt.hp"] > 30, BIG["hp"] - s["1.rt.hp"] > 120),
        {"fixed_power_of_50": (True, False), "20_to_120_by_the_targets": (False, True)}),
})
