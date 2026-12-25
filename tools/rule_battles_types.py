"""Battles for the rules about types and the type chart (tools/rule_battles.py)."""
from rule_battle_kit import *  # noqa: F403
from rule_battles_stadium0 import BIG, SAME_DAMAGE, lost

# moves
POUND, KARATE_CHOP, GUST, SAND_ATTACK, BODY_SLAM, WRAP, TWINEEDLE, BITE, SONICBOOM, ACID, EMBER = (
    1, 2, 16, 28, 34, 35, 41, 44, 49, 51, 52)
WATER_GUN, ICE_BEAM, LOW_KICK, SEISMIC_TOSS, PECK, VINE_WHIP, POISON_STING, DRAGON_RAGE, THUNDERSHOCK = (
    55, 58, 67, 69, 64, 22, 40, 82, 84)
THUNDERBOLT, EARTHQUAKE, TOXIC_MOVE, CONFUSION, NIGHT_SHADE, LICK, GLARE, LEECH_LIFE, PSYWAVE, SUPER_FANG = (
    85, 89, 92, 93, 101, 122, 137, 141, 149, 162)
# types
NORMAL, FIGHTING, FLYING, POISON, GROUND, BUG, GHOST, STEEL = 0, 1, 2, 3, 4, 7, 8, 9
FIRE, WATER, GRASS, ELECTRIC, PSYCHIC, DARK, FAIRY = 20, 21, 22, 23, 24, 27, 28
# species
CLEFAIRY, RATTATA, MAGNEMITE, JIGGLYPUFF, MR_MIME = 35, 19, 81, 39, 122

# atk, defense and special alike: a move's base damage is 42 x power / 50 + 2
EVEN = {"atk": 100, "def": 100, "spc": 100}
ROLLS = {"Battle_Random_at_Battle_ApplyDamageRandomFactor": 255, "Battle_Random_at_ProcessBattleTurn": 255}
SIDE_EFFECT = {"Battle_Random_at_BattleEffect_SecondaryStatusChance": 0}
DARK_BITE = "type.bite=dark"


def target(type1, type2=None, species=CHANSEY, **more):
    return mon(species, SPLASH, type1=type1, type2=type1 if type2 is None else type2, **{**EVEN, **BIG, **more})


def strike(move, defender, user=MEWTWO, rules="", turns=1, **rolls):
    return Battle(mon(user, move, **EVEN, **FAST), defender, "m0", "m0", turns=turns, rules=rules, **{**ROLLS, **rolls})


def b_lost(s):
    return lost(s, 1)


def b_status(s):
    return s["1.rt.status"] != 0


def b_types(s):
    return s["1.rt.type1"], s["1.rt.type2"]


def a_move_type(s):  # of the move that is loaded: effect, power, type
    return int(s["0.rt.moveCache"][4:6], 16)


def species(number):
    return Battle(mon(MEWTWO, SPLASH), mon(number, SPLASH), "m0", "m0")


def chart(move, type1, values, user=MEWTWO, rules=""):
    return strike(move, target(type1), user, rules), b_lost, values


def two(half, whole):  # the options of a matchup that one set of games has and another has not
    return {"half_damage_0_5x": half, "normal_damage_1x": whole}


def doubled(value, otherwise, other="normal_damage_1x"):
    return {"double_damage_2x": value, other: otherwise}


def fixed(move, defender, hurt, option, rules=""):
    return (strike(move, defender, rules=rules, Battle_Random_at_Battle_ResolveMoveDamage=50), b_lost,
            {option[0]: hurt, option[1]: 0})


def zero_text(s):
    said = [t for state in s["all"] for t in texts(state)]
    return lost(s, 1), any("missed" in t for t in said), any("scratch" in t for t in said)


BATTLES = {
    "type.clefairy_line": (species(CLEFAIRY), b_types,
                           {"normal": (NORMAL, NORMAL), "fairy": (FAIRY, FAIRY), "normal_fairy": (NORMAL, FAIRY)}),
    "type.rattata_line": (species(RATTATA), b_types, {"normal": (NORMAL, NORMAL), "normal_dark": (NORMAL, DARK)}),
    "type.magnemite_line": (species(MAGNEMITE), b_types,
                            {"electric": (ELECTRIC, ELECTRIC), "electric_steel": (ELECTRIC, STEEL)}),
    "type.jigglypuff_line": (species(JIGGLYPUFF), b_types, {"normal": (NORMAL, NORMAL), "normal_fairy": (NORMAL, FAIRY)}),
    "type.mr_mime": (species(MR_MIME), b_types, {"psychic": (PSYCHIC, PSYCHIC), "psychic_fairy": (PSYCHIC, FAIRY)}),
    "type.bite": (strike(BITE, idle), a_move_type, {"normal": NORMAL, "dark": DARK}),
    "type.other_move_retypes/karate_chop": (strike(KARATE_CHOP, idle), a_move_type, {"normal": NORMAL, "fighting": FIGHTING}),
    "type.other_move_retypes/gust": (strike(GUST, idle), a_move_type, {"normal": NORMAL, "flying": FLYING}),
    "type.other_move_retypes/sand_attack": (strike(SAND_ATTACK, idle), a_move_type, {"normal": NORMAL, "ground": GROUND}),
    # Gust with Attack 100 or Special 200
    "type.physical_special_split": (Battle(mon(MEWTWO, GUST, atk=100, spc=200), target(NORMAL), "m0", "m0", **ROLLS),
                                    b_lost, {"by_type": 35, "by_move": 69}),
    "type.new_type_category": (Battle(mon(MEWTWO, BITE, atk=100, spc=200), target(NORMAL), "m0", "m0", rules=DARK_BITE,
                                      **ROLLS), b_lost, {"special": 102, "physical": 52}),
    "type.ghost_vs_psychic": chart(LICK, PSYCHIC, {"no_effect_0x": 0, "double_damage_2x": 36}),
    "type.ice_vs_fire": chart(ICE_BEAM, FIRE, two(40, 81)),
    "type.bug_vs_poison": chart(LEECH_LIFE, POISON, doubled(36, 9, "half_damage_0_5x")),
    "type.poison_vs_bug": chart(POISON_STING, BUG, doubled(28, 14)),
    "type.steel_broad_resistances/normal": chart(POUND, STEEL, two(17, 35)),
    "type.steel_broad_resistances/flying": chart(PECK, STEEL, two(15, 31)),
    "type.steel_broad_resistances/bug": chart(LEECH_LIFE, STEEL, two(9, 18)),
    "type.steel_broad_resistances/grass": chart(VINE_WHIP, STEEL, two(15, 31)),
    "type.steel_broad_resistances/psychic": chart(CONFUSION, STEEL, two(22, 44), SNORLAX),
    "type.steel_broad_resistances/ice": chart(ICE_BEAM, STEEL, two(40, 81)),
    "type.steel_resists_ghost_dark/ghost": chart(LICK, STEEL, two(9, 18)),
    "type.steel_resists_ghost_dark/dark": chart(BITE, STEEL, two(26, 52), rules=DARK_BITE),
    "type.fighting_vs_steel": chart(LOW_KICK, STEEL, doubled(88, 22, "half_damage_0_5x")),
    "type.poison_vs_steel": chart(POISON_STING, STEEL, {"no_effect_0x": 0, "half_damage_0_5x": 7}),
    "type.fire_ground_vs_steel/fire": chart(EMBER, STEEL, doubled(70, 35)),
    "type.fire_ground_vs_steel/ground": chart(EARTHQUAKE, STEEL, doubled(172, 86)),
    "type.water_electric_vs_steel/water": chart(WATER_GUN, STEEL, doubled(70, 35)),
    "type.water_electric_vs_steel/electric": chart(THUNDERSHOCK, STEEL, doubled(70, 35)),
    "type.dark_vs_dark": chart(BITE, DARK, doubled(104, 26, "half_damage_0_5x"), rules=DARK_BITE),
    "type.dark_chart/dark_to_fighting": chart(BITE, FIGHTING, two(26, 52), rules=DARK_BITE),
    "type.normal_vs_dark/dark_to_normal": chart(BITE, NORMAL, two(26, 52), rules=DARK_BITE),
    "type.normal_vs_dark/normal_to_dark": chart(POUND, DARK, doubled(70, 35)),
    "type.fighting_vs_dark": chart(LOW_KICK, DARK, doubled(88, 44)),
    "type.psychic_vs_dark": chart(CONFUSION, DARK, {"no_effect_0x": 0, "half_damage_0_5x": 22}, SNORLAX),
    "type.fairy_vs_fire_ice/fire_to_fairy": chart(EMBER, FAIRY, doubled(70, 35)),
    "type.fairy_vs_fire_ice/ice_to_fairy": chart(ICE_BEAM, FAIRY, doubled(162, 81)),
    "type.poison_vs_fairy/poison_to_fairy": chart(POISON_STING, FAIRY, doubled(28, 14)),
    # 2 damage into a 0.25x matchup
    "type.zero_damage_after_resist": (Battle(mon(MEWTWO, POISON_STING, atk=1, **FAST), target(POISON, GROUND, **{"def": 255}),
                                             "m0", "m0", **ROLLS), zero_text,
                                      {"the_move_counts_as_a_miss": (0, True, False), "counts_as_a_miss_but_says": (0, False, True),
                                       "hits_for_0_damage": (0, False, False), "deals_at_least_1_damage": (1, False, False)}),
    # 44 with a roll of 217: 66 x 217 / 255, or 37 and half of it
    "type.stab_vs_weather_order": (strike(CONFUSION, target(NORMAL), Battle_Random_at_Battle_ApplyDamageRandomFactor=217),
                                   b_lost, {"same_type_bonus_type_chart_random": 56, "critical_hit_random_same_type_bonus": 55}),
    # 35, halved and then doubled
    "type.dual_type_multiplication": (strike(ACID, target(GROUND, BUG)), b_lost,
                                      {"one_after_the_other_in_chart": 34, "net_effect_first_then_doubled": 35}),
    # Wrap into a Ghost type that it holds all the same
    "type.zero_damage_still_rolls_accuracy": (Battle(mon(MEWTWO, WRAP), mon(GENGAR, DOUBLE_TEAM), "m0 m0", "m0 m0",
                                                     turns=2, rules="type.immunity_applies_to_trapping=held"),
                                              b("stage_eva"), {"yes": 7, "no": 9}),
    "type.immunity_applies_to_fixed_damage/night_shade": fixed(
        NIGHT_SHADE, target(NORMAL), 100, ("hits_normal_types", "no_effect_on_normal_types")),
    "type.immunity_applies_to_fixed_damage/seismic_toss": fixed(
        SEISMIC_TOSS, target(GHOST), 100, ("hits_ghost_types", "no_effect_on_ghost_types")),
    "type.immunity_applies_to_fixed_damage/sonic_boom": fixed(
        SONICBOOM, target(GHOST), 20, ("hits_ghost_types", "no_effect_on_ghost_types")),
    "type.immunity_applies_to_fixed_damage/super_fang": fixed(
        SUPER_FANG, target(GHOST), 450, ("hits_ghost_types", "no_effect_on_ghost_types")),
    "type.immunity_applies_to_fixed_damage/dragon_rage": fixed(
        DRAGON_RAGE, target(FAIRY), 40, ("hits_fairy_types", "no_effect_on_fairy_types")),
    "type.immunity_applies_to_fixed_damage/psywave": (
        strike(PSYWAVE, target(DARK), rules="type.psychic_vs_dark=no_effect_0x"), lambda s: lost(s, 1) > 0,
        {"hits_dark_types": True, "no_effect_on_dark_types": False}),
    "type.powder_flag_immunity": (strike(SPORE, target(GRASS)), b_status,
                                  {"no_powders_work_on_grass_types": True, "yes_grass_types_are_immune": False}),
    "type.immunity_applies_to_status_moves/glare_ghost": (strike(GLARE, target(GHOST)), b_status,
                                                          {"works_on_ghost_types": True, "no_effect_on_ghost_types": False}),
    "type.no_secondary_status_same_type/body_slam_normal": (strike(BODY_SLAM, target(NORMAL), **SIDE_EFFECT), b_status,
                                                            {"no": False, "yes": True}),
    "type.no_secondary_status_same_type/electric_moves_electric": (strike(THUNDERBOLT, target(ELECTRIC), **SIDE_EFFECT),
                                                                   b_status, {"no": False, "yes": True}),
    "type.no_secondary_status_same_type/lick_ghost": (strike(LICK, target(GHOST), **SIDE_EFFECT), b_status,
                                                      {"no": False, "yes": True}),
    # Toxic, then Twineedle with a sure side effect
    "type.status_type_immunity/steel_poison": (
        Battle(mon(MEWTWO, TOXIC_MOVE, TWINEEDLE, **EVEN, **FAST), target(STEEL), "m0 m1", "m0 m0", turns=2,
               Battle_Random_at_BattleEffect_Poison=0),
        lambda s: (s["all"][0]["1.rt.status"] != 0, b_status(s)),
        {"yes": (True, True), "only_by_the_side_effect": (False, True), "never": (False, False)}),
}
