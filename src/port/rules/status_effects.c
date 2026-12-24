// Status conditions and stat stages (battle_engine_move_mechanics.c).
#include "rule_answers.h"

#define STAT_ACCURACY 4 // BattleMonRuntime.statChanges: Attack, Defense, Speed, Special, accuracy, evasion

// After a stat stage changed: whether the Speed cut of paralysis is made (again). A Speed that changed was just worked
// out anew, without the cut.
s32 PortRule_RepeatsParalysisCut(s32 speed_changed, s32 stat) {
    if (speed_changed) {
        return TRUE;
    }
    if (stat >= STAT_ACCURACY) {
        return RULE_IS(STAT_ACCURACY_DROP_RECUTS_STATUS, CHANGED_POKEMON);
    }
    return RULE_IS(STAT_STAGE_RECALC_REAPPLIES_STATUS_PARALYSIS, ANY_CHANGE_REPEATS);
}

// the same for the Attack cut of a burn
s32 PortRule_RepeatsBurnCut(s32 attack_changed, s32 stat) {
    if (attack_changed) {
        return TRUE;
    }
    if (stat >= STAT_ACCURACY) {
        return RULE_IS(STAT_ACCURACY_DROP_RECUTS_STATUS, CHANGED_POKEMON);
    }
    return RULE_IS(STAT_STAGE_RECALC_REAPPLIES_STATUS_BURN, ANY_CHANGE_REPEATS);
}

// Blizzard's data say 77 in 256; the code makes it 26
s32 PortRule_BlizzardFreezesRarely(void) {
    return !RULE_IS(SEC_BLIZZARD, CHANCE_30_PERCENT);
}

s32 PortRule_FlinchMovesCancelRecharge(void) {
    return RULE_IS(FLN_CLEARS_RECHARGE, EVERY_HIT);
}

s32 PortRule_HazeCuresUser(void) {
    return !RULE_IS(SM_HAZE_CURES_USER, NO);
}

s32 PortRule_RestEndsBadPoison(void) {
    return !RULE_IS(PSN_TOXIC_REST, COUNTER_SURVIVES);
}

s32 PortRule_RestUndoesStatCuts(void) {
    return !RULE_IS(HEAL_REST_NO_STAT_FIX, CUT_STAYS);
}
