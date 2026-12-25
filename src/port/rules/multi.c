// Moves that strike several times, and the one-hit KO moves (BattleEffect_MultiHit, BattleEffect_OHKO,
// ProcessBattleTurn, Battle_ApplyDamage, HandleMoveEffectFlags).
#include "rule_answers.h"

// the number of strikes of a two to five hit move, 0: as the game draws it
s32 PortRule_StrikeCount(void) {
    s32 roll;

    if (!RULE_IS(MULTI_DISTRIBUTION, 2_OR_3_HITS_35_EACH)) {
        return 0;
    }
    do {
        roll = Battle_Random();
    } while (roll >= 240);
    roll %= 20;
    return roll < 7 ? 2 : roll < 14 ? 3 : roll < 17 ? 4 : 5;
}

// whether Twineedle's poison is rolled now, between two strikes, as well
s32 PortRule_PoisonsBetweenStrikes(BattleMonRuntime* user) {
    return user->moveCache.effect == EFFECT_POISON_20_PERCENT && RULE_IS(MULTI_EFFECT_ONLY_LAST, ON_EACH_STRIKE);
}

// A strike has knocked out the target: the number of strikes to announce, 0: none
s32 PortRule_HitsToAnnounce(BattleMonRuntime* user) {
    if (!(user->immobilizedReason & IMMOBILIZED_MULTI_HIT) ||
        !(RULE_IS(MULTI_COUNT_INCLUDES_KO, YES_WITH_THE_REAL_NUMBER) ||
          (RULE_IS(MULTI_COUNT_INCLUDES_KO, ONLY_IF_THE_LAST_PLANNED_STRIKE) && user->effectTurnsLeft == 1))) {
        return 0;
    }
    return user->effectCounter - user->effectTurnsLeft + 1;
}

// before the accuracy stages. TRUE: they don't count for this move
s32 PortRule_OhkoAccuracy(BattleMonRuntime* user, BattleMonRuntime* target) {
    s32 levels = user->unk_26 - target->unk_26;
    s32 accuracy = user->moveCache.accuracy;
    s32 ignores = FALSE;

    if (user->moveCache.effect != EFFECT_OHKO) {
        return FALSE;
    }
    if (RULE_IS(OHKO_ACCURACY, 76_2_PER_LEVEL_OF_ADVANTAGE)) {
        accuracy += 2 * levels;
    } else if (RULE_IS(OHKO_ACCURACY, 30_1_PER_LEVEL_OF_ADVANTAGE)) {
        accuracy = (30 + levels) * 256 / 100;
        ignores = TRUE;
    }
    user->moveCache.accuracy = accuracy > 255 ? 255 : accuracy < 1 ? 1 : accuracy;
    return ignores;
}

s32 PortRule_OhkoFails(BattleMonRuntime* user, BattleMonRuntime* target) {
    if (RULE_IS(OHKO_CONDITION, WHEN_THE_TARGETS_LEVEL_IS_HIGHER)) {
        return target->unk_26 > user->unk_26;
    }
    return user->modifiedSpeed < target->modifiedSpeed;
}

// after type and random factor: a fixed amount that they don't change, immunity apart
void PortRule_OhkoDamage(BattleMonRuntime* user, u16* damage, u8* effectiveness) {
    if (user->moveCache.effect == EFFECT_OHKO && sBattleMoveFailed == 0 &&
        RULE_IS(OHKO_DAMAGE_AFTER_TYPE, NO_A_FIXED_LETHAL_AMOUNT)) {
        *damage = 0xFFFF;
        *effectiveness = 0xA;
    }
}
