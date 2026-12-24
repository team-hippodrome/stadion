// Substitute: what breaking it ends (Battle_ApplyDamage) and what it keeps out (HandleMoveEffectFlags).
#include "rule_answers.h"

s32 PortRule_BrokenSubstituteEndsMultiHit(void) {
    return !RULE_IS(MULTI_SUB_BREAK_MID, STRIKES_GO_ON);
}

s32 PortRule_BrokenSubstituteSavesExploder(void) {
    return RULE_IS(EXPLOSION_ON_MISS, SURVIVES_BREAKING_SUBSTITUTE);
}

s32 PortRule_SubstituteStops(s32 effect, s32 games_own) {
    switch (effect) {
        case EFFECT_SLEEP:
            return !RULE_IS(SUB_BLOCKS_STATUS_SLEEP, WORKS);
        case EFFECT_PARALYZE:
            return !RULE_IS(SUB_BLOCKS_STATUS_PARALYSIS, WORKS);
        case EFFECT_LEECH_SEED:
            return !RULE_IS(SUB_BLOCKS_LEECH_SEED, WORKS);
        case EFFECT_DISABLE:
            return !RULE_IS(SM_DISABLE_BLOCKED_BY_SUB, WORKS);
    }
    return games_own;
}

s32 PortRule_SubstituteStopsConfusionChance(void) {
    return !RULE_IS(SUB_BLOCKS_SECONDARY, ALL_EXCEPT_THE_CHANCE_TO_CONFUSE);
}

s32 PortRule_SubstituteCostsTooMuch(s32 cost, s32 hp) {
    return RULE_IS(SUB_HP_25_PERCENT_FAINT, YES_AND_THE_USER_DROPS) ? cost > hp : cost >= hp;
}
