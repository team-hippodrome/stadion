// Critical hits: how often (Battle_CheckCriticalHit, BattleAI_EstimateCriticalHitChance).
#include "rule_answers.h"
#include "src/gb_data.h"

// The highest chance the games know is 255 in 256; an exact one is certain.
static s32 AtItsCap(s32 chance) {
    return (chance == 255 && RULE_IS(RNG_CHANCES, EXACT)) ? 256 : chance;
}

// chance: the game's own result for the same attacker and move
s32 PortRule_CritChance(s32 chance, s32 base_speed, s32 focus_energy, s32 high_crit) {
    if (RULE_IS(CRIT_RATE_FORMULA, SPEED_PLUS_76) && RULE_IS(CRIT_FOCUS_ENERGY, RAISES)) {
        return AtItsCap(chance);
    }

    // twice the chance of a normal move, as the games work it out
    chance = RULE_IS(CRIT_RATE_FORMULA, HALF_SPEED) ? base_speed >> 1 : (base_speed + 76) >> 2;
    if (!focus_energy) {
        chance *= 2;
    } else if (RULE_IS(CRIT_FOCUS_ENERGY, QUARTERS)) {
        chance >>= 1;
    } else {
        chance = chance * 4 + 160;
    }

    chance = high_crit ? chance * 4 : chance >> 1;
    return AtItsCap(chance > 255 ? 255 : chance < 1 ? 1 : chance);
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
            const SpeciesData* species = &gSpeciesData[SpeciesInBattle(mon) - 1];
            s32 base = special ? species->baseSpecial : defending ? species->baseDefense : species->baseAttack;
            s32 dv = (mon->unk_24 >> (special ? 0 : defending ? 8 : 12)) & 0xF;

            return (base + dv) * 2 * mon->unk_26 / 100 + 5;
        }
        return games_own;
    }
    if ((mon->uniqueStatusFlags & UNIQUE_STATUS_TRANSFORM) && RULE_IS(CRIT_TRANSFORMED_STATS, ITS_OWN_ORIGINAL_STATS)) {
        own = &sActivePokemon[mon == &sActivePokemon[1]->state.runtime]->teamRoster->pokemonPicked[StateOf(mon)->rosterIndex];
        return special ? own->special : defending ? own->defense : own->attack;
    }
    return games_own;
}

// the stats of a critical hit, which ignores all changes
void PortRule_CritStats(BattleMonRuntime* user, BattleMonRuntime* target, s32 special, u16* attack, u16* defense) {
    *attack = CritStat(user, special, FALSE, *attack);
    *defense = CritStat(target, special, TRUE, *defense);
}
