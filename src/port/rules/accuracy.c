// Accuracy and evasion (HandleMoveEffectFlags, ApplyAccuracyStageMultipliers, ProcessBattleTurn).
#include "rule_answers.h"

// stages -6 to +6
static StatStageMultiplier sSecondTable[] = {
    { 33, 100 }, { 36, 100 }, { 43, 100 }, { 50, 100 }, { 60, 100 }, { 75, 100 }, { 100, 100 },
    { 133, 100 }, { 166, 100 }, { 200, 100 }, { 233, 100 }, { 133, 50 }, { 3, 1 },
};
static StatStageMultiplier sThirds[] = {
    { 3, 9 }, { 3, 8 }, { 3, 7 }, { 3, 6 }, { 3, 5 }, { 3, 4 }, { 1, 1 },
    { 4, 3 }, { 5, 3 }, { 6, 3 }, { 7, 3 }, { 8, 3 }, { 9, 3 },
};

StatStageMultiplier* PortRule_AccuracyStages(void* accuracy_table, StatStageMultiplier* general_table) {
    if (RULE_IS(STAT_STAGE_TABLE_ACCURACY, TABLE_33_TO_300_WITH_60)) {
        return sSecondTable;
    }
    if (RULE_IS(STAT_STAGE_TABLE_ACCURACY, EXACT_THIRDS_ONE_COMBINED_STAGE)) {
        return sThirds;
    }
    return RULE_IS(STAT_STAGE_TABLE_ACCURACY, GENERAL_TABLE) ? general_table : accuracy_table;
}

static s32 Scaled(s32 value, const StatStageMultiplier* factor) {
    return value * factor->multiplier / factor->divisor;
}

// The accuracy after both sides' stages, where the game's own two steps don't give it. -1: they do
s32 PortRule_StagedAccuracy(s32 accuracy, s32 accuracy_stage, s32 evasion_stage, const StatStageMultiplier* table,
                            s32 effect) {
    s32 stage, value;

    if (effect == 0x26 && RULE_IS(ACC_OHKO_STAGE_INTERACTION, NO_STAGES_ARE_IGNORED)) {
        return accuracy;
    }
    if (RULE_IS(ACC_FORMULA_COMBINATION, ONE_COMBINED_STAGE)) {
        stage = accuracy_stage - (evasion_stage - 7);
        stage = stage < 1 ? 1 : stage > 13 ? 13 : stage;
        value = Scaled(accuracy, &table[stage - 1]);
        return value > 255 ? 255 : value;
    }
    return -1;
}

// Stomp and Body Slam against a Pokémon that used Minimize, which is remembered until it leaves
s32 PortRule_SwiftIgnoresStages(void) {
    return !RULE_IS(ACC_SWIFT_ALWAYS_HITS_ACCURACY, NORMAL_ROLL);
}

// Thrash, Petal Dance and Rage roll every turn. Without a fresh start the stages count again on last turn's result.
// (The move cache has no effect while they go on, so the user's state tells them. The last turn of Thrash has already
// let go of the user, but its cache still has no effect.)
s32 PortRule_AccuracyStartsFresh(BattleMonRuntime* user) {
    s32 last_turn = user->moveCache.effect == 0 && user->usedMove >= POUND && user->usedMove <= STRUGGLE &&
                    gMoveData[user->usedMove - 1].effect == EFFECT_THRASH_PETAL_DANCE;

    if ((user->immobilizedReason & IMMOBILIZED_THRASHING) || last_turn) {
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
    return !RULE_IS(ACC_SWIFT_ALWAYS_HITS_VS_FLY_DIG, ONLY_IF_THE_TARGET_HAS) &&
           !RULE_IS(ACC_SWIFT_ALWAYS_HITS_VS_FLY_DIG, NO_SWIFT_MISSES);
}

// Fly and Dig are looked at before anything lets Swift through, a Substitute included
s32 PortRule_SwiftMissesInTheAir(const BattleMonRuntime* target) {
    return (target->immobilizedReason & IMMOBILIZED_SEMI_INVULNERABLE) &&
           RULE_IS(ACC_SWIFT_ALWAYS_HITS_VS_FLY_DIG, NO_SWIFT_MISSES);
}

s32 PortRule_SwiftNeverMisses(void) {
    return RULE_IS(ACC_SWIFT_ALWAYS_HITS_ACCURACY, IT_NEVER_MISSES);
}
