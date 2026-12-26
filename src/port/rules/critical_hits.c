// Critical hits: how often (Battle_CheckCriticalHit, BattleAI_EstimateCriticalHitChance).
#include "rule_answers.h"
#include "pokemon.h"
#include "src/gb_data.h"

// The highest chance the games know is 255 in 256; an exact one is certain.
static s32 AtItsCap(s32 chance) {
    return (chance == 255 && (RULE_IS(RNG_CHANCES, EXACT) || RULE_IS(RNG_CHANCES, SIDE_EFFECTS_ONE_MORE))) ? 256 : chance;
}

// The fixed chances of the later games, by stage
static const s32 sStages17[5] = { 17, 32, 64, 85, 128 }; // of 256
static const s32 sStages16[5] = { 16, 32, 64, 85, 128 }; // of 256
static const s32 sStages24[5] = { 1, 3, 12, 24, 24 };    // of 24

static s32 Of256(const s32* table, s32 stage) {
    return table == sStages24 ? (table[stage] * 256 + 12) / 24 : table[stage];
}

static s32 SpeciesInBattle(const BattleMonRuntime* mon);

// whether nothing raises this Pokémon's rate
static s32 NeverRaised(const BattleMonRuntime* user) {
    s32 species = SpeciesInBattle(user);

    return (species == CHANSEY || species == FARFETCH_D) && RULE_IS(CRIT_CHANSEY_FARFETCHD, NEVER_RAISED);
}

// base_speed: the species' Speed. chance: the game's own result for the same attacker and move
s32 PortRule_CritChance(const BattleMonRuntime* user, s32 chance, s32 base_speed, s32 high_move) {
    s32 raised = !NeverRaised(user);
    s32 focus_energy = raised && (user->volatileStatusFlags & VOLATILE_STATUS_FOCUS_ENERGY);
    s32 high_crit = raised && high_move;
    const s32* fixed = RULE_IS(CRIT_RATE_FORMULA, FIXED_STAGES_FROM_17_OUT)     ? sStages17
                       : RULE_IS(CRIT_RATE_FORMULA, FIXED_STAGES_FROM_1_IN_16) ? sStages16
                       : RULE_IS(CRIT_RATE_FORMULA, FIXED_STAGES_FROM_1_IN_24) ? sStages24
                                                                               : NULL;
    s32 focus_stages = !focus_energy                                       ? 0
                       : RULE_IS(CRIT_FOCUS_ENERGY, ONE_STAGE_UP_32_OUT)   ? 1
                       : RULE_IS(CRIT_FOCUS_ENERGY, TWO_STAGES_UP_1_IN_4)  ? 2
                       : RULE_IS(CRIT_FOCUS_ENERGY, TWO_STAGES_UP_1_IN_2)  ? 2
                                                                           : 0;
    s32 high_stages = !high_crit                                            ? 0
                      : RULE_IS(CRIT_HIGH_CRIT_MULTIPLIER, TWO_STAGES_UP_64_OUT) ? 2
                      : RULE_IS(CRIT_HIGH_CRIT_MULTIPLIER, ONE_STAGE_UP_1_IN_8)  ? 1
                                                                                 : 0;
    s32 old_focus = focus_energy && focus_stages == 0;
    s32 eightfold = high_crit && high_stages == 0;

    if (fixed != NULL) {
        chance = Of256(fixed, focus_stages + high_stages);
        if (old_focus) {
            chance = RULE_IS(CRIT_FOCUS_ENERGY, QUARTERS) ? chance >> 2 : chance + 80;
        }
        if (eightfold) {
            chance *= 8;
        }
    } else {
        // twice the chance of a normal move, as the games work it out
        chance = RULE_IS(CRIT_RATE_FORMULA, HALF_SPEED) ? base_speed >> 1 : (base_speed + 76) >> 2;
        if (!old_focus) {
            chance *= 2;
        } else if (RULE_IS(CRIT_FOCUS_ENERGY, QUARTERS)) {
            chance >>= 1;
        } else {
            chance = chance * 4 + 160;
        }

        chance = eightfold ? chance * 4 : chance >> 1;

        // Stages on a chance by Speed: in the proportion of the table of the rule that gives them
        if (high_stages != 0) {
            const s32* table = high_stages == 2 ? sStages17 : sStages24;

            chance = chance * table[high_stages] / table[0];
        }
        if (focus_stages != 0) {
            const s32* table = focus_stages == 1                                 ? sStages17
                               : RULE_IS(CRIT_FOCUS_ENERGY, TWO_STAGES_UP_1_IN_4) ? sStages16
                                                                                  : sStages24;

            chance = chance * table[focus_stages] / table[0];
        }
    }
    // a fixed table's last stage is certain
    if (fixed == sStages24 && chance >= 256) {
        return 256;
    }
    return AtItsCap(chance > 255 ? 255 : chance < 1 ? 1 : chance);
}

// whether the roll, a random byte, is a critical hit. 1 in 24 is not a whole number of 256ths.
s32 PortRule_CritHits(s32 roll, s32 chance) {
    if (chance == Of256(sStages24, 0) && RULE_IS(CRIT_RATE_FORMULA, FIXED_STAGES_FROM_1_IN_24)) {
        while (roll >= 240) {
            roll = Battle_Random();
        }
        return roll % 24 == 0;
    }
    return roll < chance;
}

// games_own: whether the game counts the move among those with a high rate
s32 PortRule_IsHighCrit(s32 move, s32 games_own) {
    if (move == RAZOR_WIND) {
        return RULE_IS(CRIT_HIGH_CRIT_MOVES_RAZOR_WIND, RAISED_RATE);
    }
    if (move == SKY_ATTACK) {
        return RULE_IS(CRIT_HIGH_CRIT_MOVES_SKY_ATTACK, RAISED_RATE);
    }
    return games_own;
}

s32 PortRule_FocusEnergyHelps(void) {
    return !RULE_IS(CRIT_FOCUS_ENERGY, QUARTERS);
}

static ActivePokemonState* StateOf(const BattleMonRuntime* mon) {
    return &sActivePokemon[mon == &sActivePokemon[1]->state.runtime]->state;
}

static s32 SpeciesInBattle(const BattleMonRuntime* mon) {
    return (mon->uniqueStatusFlags & UNIQUE_STATUS_TRANSFORM) ? StateOf(mon)->transformedIntoSpecies : mon->id;
}

// whose base Speed counts
s32 PortRule_CritSpecies(BattleMonRuntime* user) {
    return RULE_IS(CRIT_BASE_SPEED_SOURCE, THE_SPECIES_IT_COPIED) ? SpeciesInBattle(user) : user->id;
}

// special: Special, not Attack or Defense
static s32 CritStat(BattleMonRuntime* mon, s32 special, s32 defending, s32 games_own) {
    BattleMon* own;

    if (IsCom(mon)) {
        if (RULE_IS(CRIT_AI_STATS_WITHOUT_STATEXP, RECALCULATED_WITHOUT_STAT_EXPERIENCE)) {
            s32 base = Rules_BaseOf(SpeciesInBattle(mon), special, defending);
            s32 dv = (mon->dvs >> (special ? 0 : defending ? 8 : 12)) & 0xF;

            return (base + dv) * 2 * mon->level / 100 + 5;
        }
        return games_own;
    }
    if ((mon->uniqueStatusFlags & UNIQUE_STATUS_TRANSFORM) && RULE_IS(CRIT_TRANSFORMED_STATS, ITS_OWN_ORIGINAL_STATS)) {
        own = &sActivePokemon[mon == &sActivePokemon[1]->state.runtime]->teamRoster->pokemonPicked[StateOf(mon)->rosterIndex];
        return Rules_PartyStat(own, special, defending);
    }
    return games_own;
}

// whether a change the attacker or target has made counts for this critical hit. stage: of the stat in question
static s32 Kept(s32 attack_stage, s32 defense_stage, s32 stage, s32 helps_attacker) {
    if (RULE_IS(CRIT_STAT_STAGES, ALL_UNLESS_THE_ATTACKERS_STAGE)) {
        return attack_stage > defense_stage;
    }
    if (RULE_IS(CRIT_STAT_STAGES, ONLY_THE_ATTACKERS_DROPS)) {
        return helps_attacker ? stage < 7 : stage > 7;
    }
    return FALSE;
}

// whether the burn of its user weakens this physical hit
s32 Rules_BurnCounts(BattleMonRuntime* user, BattleMonRuntime* target, s32 crit) {
    if (!(user->pendingStatusCondition & STATUS_BURN)) {
        return FALSE;
    }
    if (!crit || RULE_IS(DMG_BURN_HALVING_ON_CRITS, CRITICAL_HITS_ARE_STILL_HALVED)) {
        return TRUE;
    }
    return RULE_IS(DMG_BURN_HALVING_ON_CRITS, IGNORED_UNLESS_THE_ATTACKERS_STAGE_BEATS) &&
           user->statChanges[0] > Rules_DefendingStage(target, FALSE);
}

// whether the target's screen protects against this hit
s32 Rules_ScreenCounts(BattleMonRuntime* user, BattleMonRuntime* target, s32 special, s32 crit) {
    if (!crit) {
        return TRUE;
    }
    return RULE_IS(DMG_SCREENS_IGNORED_BY_CRIT, IGNORED_UNLESS_THE_ATTACKERS_STAGE_BEATS) &&
           user->statChanges[special ? 3 : 0] > Rules_DefendingStage(target, special);
}

// The stats of a critical hit: which of the changes it ignores. attack, defense: the unchanged stats come in
void PortRule_CritStats(BattleMonRuntime* user, BattleMonRuntime* target, s32 special, u16* attack, u16* defense) {
    s32 attack_stage = user->statChanges[special ? 3 : 0];
    s32 defense_stage = Rules_DefendingStage(target, special);
    s32 unchanged_attack = CritStat(user, special, FALSE, *attack);
    s32 unchanged_defense = CritStat(target, special, TRUE, *defense);
    s32 value = unchanged_attack;
    s32 has_cut = FALSE;

    if (Kept(attack_stage, defense_stage, attack_stage, FALSE)) {
        value = special ? user->modifiedSpecial : user->modifiedAttack;
        has_cut = !special && (user->pendingStatusCondition & STATUS_BURN) && PortRule_BurnCutsTheStat();
    }
    // the cut that the stored stat has, or has not
    if (!special && PortRule_BurnCutsTheStat()) {
        s32 wanted = Rules_BurnCounts(user, target, TRUE);

        if (has_cut && !wanted) {
            value = PortRule_Staged(unchanged_attack, attack_stage);
        } else if (!has_cut && wanted) {
            value >>= 1;
            if (value == 0 && PortRule_CutLeavesOne()) {
                value = 1;
            }
        }
    }
    *attack = value;

    *defense = unchanged_defense;
    if (Kept(attack_stage, defense_stage, defense_stage, TRUE)) {
        *defense = special ? PortRule_SpDef(target, target->modifiedSpecial) : target->modifiedDefense;
    }
    if (Rules_ScreensDouble() && Rules_ScreenCounts(user, target, special, TRUE) &&
        (target->uniqueStatusFlags & (special ? UNIQUE_STATUS_LIGHT_SCREEN : UNIQUE_STATUS_REFLECT))) {
        *defense *= 2;
    }
}
