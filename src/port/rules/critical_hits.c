// Critical hits: how often (Battle_CheckCriticalHit, BattleAI_EstimateCriticalHitChance).
#include "rule_answers.h"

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
