"""Battles for the computer opponents, their messages and the other rules of that chapter (tools/rule_battles.py)."""
from rule_battle_kit import *  # noqa: F403
from rule_battles_stadium0 import BIG, STAYS, com, first_choice, BATTLES as STADIUM0

SPLASH, TACKLE, TOXIC_MOVE, PSYCHIC_MOVE, THUNDER_WAVE, THUNDERBOLT, FLAMETHROWER, SURF = 150, 33, 92, 94, 86, 85, 53, 57
SWORDS_DANCE, HARDEN, AMNESIA, ICE_BEAM, MEGA_PUNCH, STUN_SPORE, VINE_WHIP, LEECH_SEED, FISSURE = 14, 106, 133, 58, 5, 78, 22, 73, 90
BULBASAUR, VENUSAUR, BLASTOISE, GEODUDE, DEWGONG, GENGAR, GYARADOS, DRAGONITE = 1, 3, 9, 74, 87, 94, 130, 149
CHANSEY, SNORLAX, MEWTWO, CATERPIE, SPORE, SLASH = 113, 143, 150, 10, 147, 163
SLEEP = 0x07

# the computer breaks a tie with the first of the moves
FIRST = {"BattleAI_RandomBelowInclusive_at_ComPoints_Move": 0, "BattleAI_RandomBelowInclusive_at_ComPoints_Switch": "0" + ",255" * 60}
# the scripts' computer: no lucky roll keeps points back, and a teammate that would do is taken
SCRIPTS = {"BattleAI_RandomBelowInclusive_at_Chance": 255, "BattleAI_RandomBelowInclusive_at_Defender": 0,
           "BattleAI_RandomBelowInclusive_at_ComScripts_Switch": 9}
POINTS = "ai.move_choice=points_per_move_from_up"


def named(name, battle):
    """the computer's trainer is of this class"""
    battle.lines.append(f"trainer 1 {name}")
    return battle


def said(*words):
    """which of these the first of the failure texts has"""
    def look(s):
        for e in s["all"]:
            for t in texts(e):
                for word in words:
                    if word in t:
                        return word
        return None
    return look


def last_said(*words):
    def look(s):
        return next((w for e in reversed(s["all"]) for t in texts(e) for w in words if w in t), None)
    return look


def used(s):
    return s["1.rt.used_move"]


def opening(s):  # the computer's move on the first turn
    return next(e["1.rt.used_move"] for e in s["all"] if e["1.rt.used_move"])


def species(s):
    return s["1.rt.species"]


def old(rule):
    return dict(STADIUM0[rule][2])


BATTLES = {
    # Toxic, Psychic and Thunder Wave against Snorlax. Points: nothing tells them apart. With the fourth rule's wrong
    # comparison the neutral attack counts as super effective. By damage and effect, Psychic's 64 of 255 in 900 HP
    # (times 98) is worth more than paralysis (38 times 128)
    # The scripts find paralysis worth more, for the slower Chansey; they do not try it on a Pokémon that has a status.
    "ai.move_choice": (com([mon(MEWTWO, TOXIC_MOVE, PSYCHIC_MOVE, THUNDER_WAVE)], **FIRST).also(
                           com([mon(CHANSEY, PSYCHIC_MOVE, THUNDER_WAVE, spd=20)], **SCRIPTS),
                           com([mon(CHANSEY, PSYCHIC_MOVE, THUNDER_WAVE, spd=20)],
                               mon(SNORLAX, SPLASH, maxhp=900, hp=900, status=8), **SCRIPTS)),
                       lambda s: (first_choice(s), s["also"][0]["1.rt.used_move"], s["also"][1]["1.rt.used_move"]), {
        "points_per_move_from_up": ((MEWTWO, TOXIC_MOVE), THUNDER_WAVE, PSYCHIC_MOVE),
        "the_same_system_with_a_fourth": ((MEWTWO, PSYCHIC_MOVE), PSYCHIC_MOVE, PSYCHIC_MOVE),
        "a_fixed_list_of_priorities": ((MEWTWO, TOXIC_MOVE), THUNDER_WAVE, PSYCHIC_MOVE),
        "score_from_an_exchange_of_damage": ((MEWTWO, PSYCHIC_MOVE), THUNDER_WAVE, PSYCHIC_MOVE),
        "score_for_every_move_of_every": ((MEWTWO, PSYCHIC_MOVE), THUNDER_WAVE, PSYCHIC_MOVE),
        "points_from_scripts": ((MEWTWO, TOXIC_MOVE), THUNDER_WAVE, PSYCHIC_MOVE)}),
    # frozen; the Juggler makes its roll, and the next one in the party comes in
    # Second battle: a faster Chansey takes an Earthquake, and Gyarados is immune to it and can Surf Geodude.
    "ai.switch": (named("JUGGLER", com([mon(MEWTWO, TACKLE, status=0x20), mon(CHANSEY, TACKLE),
                                        mon(GENGAR, TACKLE, 153)], **STAYS, **FIRST)).also(
                      com([mon(CHANSEY, TACKLE, **FAST), mon(SNORLAX, SURF), mon(GYARADOS, SURF)],
                          mon(GEODUDE, 89, atk=20, maxhp=900, hp=900), "m0 m0", turns=2, **STAYS, **SCRIPTS)),
                  lambda s: (species(s), species(s["also"][0])), {
        "when_frozen_badly_poisoned_asleep": (GENGAR, GYARADOS), "by_a_probability_from_comparing_match": (MEWTWO, CHANSEY),
        "only_juggler_agatha_and_cooltrainer_f": (CHANSEY, CHANSEY), "the_same_three_with_other_chances": (CHANSEY, CHANSEY),
        "when_a_switch_scores_higher_than": (MEWTWO, GYARADOS), "when_a_teammate_suits_better": (MEWTWO, GYARADOS)}),
    # Second battle: Venusaur and Blastoise both have a super effective move for Geodude, Dragonite only a strong one.
    "rule.trainer_sendout_order": (STADIUM0["rule.trainer_sendout_order"][0].also(
        com([mon(CATERPIE, SPLASH, maxhp=20, hp=1), mon(DRAGONITE, SLASH, atk=900), mon(VENUSAUR, VINE_WHIP),
             mon(BLASTOISE, SURF)], mon(GEODUDE, TACKLE, **BIG, **FAST), "m0 m0", turns=2, **STAYS)),
        lambda s: (species(s), species(s["also"][0])), {
        "the_best_match_up_relaxing": (GENGAR, BLASTOISE), "best_match_up_or_a_random": (SNORLAX, VENUSAUR),
        "the_next_living_pokemon_in_party": (CHANSEY, DRAGONITE), "the_best_scoring_pokemon_and_move": (SNORLAX, BLASTOISE),
        "a_super_effective_move_or_the_most_damage": (SNORLAX, VENUSAUR)}),
    "ai.predicts_switch": (STADIUM0["ai.predicts_switch"][0], first_choice, {
        **old("ai.predicts_switch"), "yes_unless_the_trainers_profile_forbids": (34, ICE_BEAM)}),
    # Lt. Surge against Gyarados, second turn: Thunderbolt is super effective, Swords Dance sets up
    "ai.class_rule_table": (named("SURGE", com([mon(MEWTWO, SPLASH, SWORDS_DANCE, THUNDERBOLT)],
                                               a=mon(GYARADOS, SPLASH, **BIG), turns=2, rules=POINTS, **FIRST)), used, {
        "the_first_table": THUNDERBOLT, "four_classes_ignore_types": SPLASH, "every_class_has_the_type_rule": SWORDS_DANCE}),
    # Tackle is resisted and no other of the four does damage; behind them stands 0x98, a Water attack. Then every move
    # of the Normal type scores worse, and Amnesia is left
    "ai.better_move_scan_overrun": (com([mon(MEWTWO, TACKLE, AMNESIA, SWORDS_DANCE, HARDEN)],
                                        a=mon(GEODUDE, SPLASH, **BIG), rules=POINTS, **FIRST), used,
                                    {"at_most_four": TACKLE, "up_to_255_bytes_far_beyond": AMNESIA}),
    "ai.dewgong_type_blind": (named("LORELEI", com([mon(DEWGONG, TACKLE, SURF)], a=mon(GEODUDE, SPLASH, **BIG),
                                                   rules=POINTS, **FIRST)), used,
                              {"yes_40_of_the_time": TACKLE, "no": SURF}),
    # a changes Blastoise for Venusaur while the computer decides
    "ai.reaction_to_player_switch": (Battle([mon(BLASTOISE, SPLASH), mon(VENUSAUR, SPLASH)],
                                            mon(MEWTWO, THUNDERBOLT, FLAMETHROWER, **BIG), "s1", None, rules=POINTS,
                                            **FIRST), opening,
                                     {"yes": FLAMETHROWER, "no_it_decides_at_the_same": THUNDERBOLT}),
    # the computer's choice between two equal moves; the battle's generator says 1, its own says 0
    "rng.com_separate": (com([mon(MEWTWO, SPLASH, HARDEN)], rules=POINTS,
                             Battle_Random_at_PortRule_ComSharesRandom=1, **FIRST), used,
                         {"yes_one_shared_generator": HARDEN, "no_the_computer_has_its_own": SPLASH}),
    # a knocks Caterpie out (the computer is given a rule by which it never withdraws it). Offered a free switch it takes it, and attacks on turn 2; else turn 2 is the switch
    "rule.shift_set": (Battle([mon(MEWTWO, SLASH), mon(MEWTWO, TACKLE)],
                              [mon(CATERPIE, SPLASH, hp=1), mon(CHANSEY, SPLASH, **BIG)], "m0 s1 m0", None, turns=2,
                              rules="ai.switch=only_juggler_agatha_and_cooltrainer_f"),
                       lambda s: any("tackle" in t for t in texts(s["all"][1])),
                       {"yes_with_the_shift_battle_style": True, "never": False}),
    "rule.ohko_evasion_clause": (Battle(mon(MEWTWO, FISSURE, TACKLE), mon(CHANSEY, SPLASH), "m0", "m0"),
                                 lambda s: s["1.rt.hp"] == 0, {"no_ban": True, "banned_in_smogon_formats_allowed": False}),
    "msg.evade_text_1_256": (Battle(mon(MEWTWO, MEGA_PUNCH), idle, "m0", "m0", Battle_RandomAccuracy=255),
                             said("evaded", "missed"),
                             {"no_the_ordinary_miss_text": "missed", "yes_evaded_the_attack": "evaded"}),
    # Stun Spore misses with 255 (rolled twice: Stadium 1 rolls again after one), then Mega Punch with 254
    "msg.evade_stale_flag": (Battle(mon(MEWTWO, STUN_SPORE, MEGA_PUNCH, **FAST), idle, "m0 m1", "m0 m0", turns=2,
                                    rules="msg.evade_text_1_256=yes_evaded_the_attack", Battle_RandomAccuracy="255,255,254"),
                             last_said("evaded", "missed"), {"no": "missed", "yes_after_a_status_move_missed": "evaded"}),
    "msg.leech_seed_failure": (Battle(mon(MEWTWO, LEECH_SEED), mon(VENUSAUR, SPLASH), "m0", "m0"),
                               said("evaded", "failed", "affect", "effect"),
                               {"evaded_the_attack_for_every_reason": "evaded", "but_it_failed_for_every_reason": "failed",
                                "different_texts_for_a_miss_grass": "effect"}),
    "ui.sub_took_damage_text": (Battle(mon(MEWTWO, SLASH, atk=999), mon(CHANSEY, SUBSTITUTE, **FAST), "m0", "m0",
                                       Battle_Random_at_Battle_CheckCriticalHit=0),
                                lambda s: any("took the attack" in t for t in texts(s)),
                                {"yes_followed_by_the_text": True, "no_only_the_text_for_breaking": False}),
    # Tackle against Gengar leaves the mark, the next Pokemon is missed in the ordinary way
    "msg.zero_damage_stale_flag": (Battle(mon(MEWTWO, TACKLE, MEGA_PUNCH, **FAST),
                                          [mon(GENGAR, SPLASH), mon(SNORLAX, SPLASH)], "m0 m1", "m0 s1", turns=2,
                                          rules="type.zero_damage_after_resist=counts_as_a_miss_but_says",
                                          Battle_RandomAccuracy="0,254"),
                                   last_said("scratch", "missed"), {"no": "missed", "yes_after_an_attack": "scratch"}),
    "slp.clause_blocked_message": (Battle(mon(MEWTWO, SPORE), [idle, mon(SNORLAX, SPLASH)], "m0 m0", "m0 s1", turns=2),
                                   last_said("sleep clause", "failed"),
                                   {"only_the_ordinary_failure_text": "failed", "the_clause_is_named": "sleep clause"}),
}

NO_BATTLE = {
    "slp.clause_covers_partner": "scripted battles have no tag teams",
    "rng.timer_stepped": "a scripted battle forces every roll",
    "msg.disabled_move_menu": "only what the move menu shows",
    "ui.hp_display": "only what is drawn",
    "ui.charge_turn_substitute": "only the animation",
    "ui.side_status_shake_player": "only the picture shakes",
}
