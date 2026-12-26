// What a chance in percent comes to when it is rolled with random bytes: one answer for every roll of the battle.
#include "rule_answers.h"

// Exactly percent in 100. When the first byte is on the border, the next ones decide.
static s32 ExactChance(s32 roll, s32 percent) {
    s32 rest = percent * 256;

    while (roll == rest / 100) {
        rest = (rest % 100) * 256;
        if (rest == 0) {
            return FALSE;
        }
        roll = Battle_Random();
    }
    return roll < rest / 100;
}

// all chances but those of side effects are
static s32 AreExact(void) {
    return RULE_IS(RNG_CHANCES, EXACT) || RULE_IS(RNG_CHANCES, SIDE_EFFECTS_ONE_MORE);
}

s32 Rules_PlainChanceComesUp(s32 roll, s32 percent) {
    if (AreExact()) {
        return ExactChance(roll, percent);
    }
    if (RULE_IS(RNG_CHANCES, ONE_LESS)) {
        return roll < percent * 255 / 100;
    }
    return roll < (percent * 256 + 99) / 100;
}

// of a side effect
s32 PortRule_ChanceComesUp(s32 roll, s32 percent) {
    return Rules_PlainChanceComesUp(roll, percent + RULE_IS(RNG_CHANCES, SIDE_EFFECTS_ONE_MORE));
}

s32 Rules_ConfusionChanceComesUp(s32 roll) {
    if (RULE_IS(RNG_CHANCES, X_OF_256) && RULE_IS(RNG_CHANCES_CONFUSION, YES)) {
        return roll < 25;
    }
    return PortRule_ChanceComesUp(roll, 10);
}

s32 PortRule_FullyParalyzed(s32 roll) {
    return AreExact() ? ExactChance(roll, 25) : roll < 63;
}

// Accuracy is a byte, 255 for a sure move (100% and no stages against it).
#define SURE 255

// (rolling again would spoil an exact chance)
s32 PortRule_AccuracyRollsAgain(s32 accuracy) {
    if (RULE_IS(ACC_ONE_IN_256_MISS, YES) || RULE_IS(ACC_ONE_IN_256_MISS, NO)) {
        return FALSE;
    }
    return accuracy == SURE || !AreExact();
}

s32 PortRule_AccuracyMisses(s32 roll, s32 accuracy) {
    if (accuracy == SURE) {
        return roll == SURE && !RULE_IS(ACC_ONE_IN_256_MISS, NO);
    }
    if (AreExact()) {
        return !ExactChance(roll, (accuracy * 100 + 254) / 255); // the byte is the percentage rounded down
    }
    return roll >= accuracy;
}
