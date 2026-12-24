// Accuracy and evasion (HandleMoveEffectFlags, ApplyAccuracyStageMultipliers, ProcessBattleTurn).
#include "rule_answers.h"

StatStageMultiplier* PortRule_AccuracyStages(void* accuracy_table, StatStageMultiplier* general_table) {
    return RULE_IS(STAT_STAGE_TABLE_ACCURACY, GENERAL_TABLE) ? general_table : accuracy_table;
}

s32 PortRule_SwiftIgnoresStages(void) {
    return !RULE_IS(ACC_SWIFT_ALWAYS_HITS_ACCURACY, NORMAL_ROLL);
}

// Thrash, Petal Dance and Rage roll every turn. Without a fresh start the stages count again on last turn's result.
// (The move cache has no effect while they go on, so the user's state tells them.)
s32 PortRule_AccuracyStartsFresh(BattleMonRuntime* user) {
    if (user->immobilizedReason & IMMOBILIZED_THRASHING) {
        return !RULE_IS(RAMPAGE_ACCURACY_THRASH, COMPOUNDS);
    }
    if (user->volatileStatusFlags & VOLATILE_STATUS_RAGE) {
        return !RULE_IS(RAMPAGE_ACCURACY_RAGE, COMPOUNDS);
    }
    return TRUE;
}

s32 PortRule_BideReleaseCanMiss(void) {
    return !RULE_IS(BIDE_VS_FLY_DIG_SUB, HITS);
}

s32 PortRule_SwiftHitsFlyAndDig(void) {
    return !RULE_IS(ACC_SWIFT_ALWAYS_HITS_VS_FLY_DIG, ONLY_IF_THE_TARGET_HAS);
}

s32 PortRule_SwiftNeverMisses(void) {
    return RULE_IS(ACC_SWIFT_ALWAYS_HITS_ACCURACY, IT_NEVER_MISSES);
}
