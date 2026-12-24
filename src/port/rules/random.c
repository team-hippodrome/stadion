// Random numbers (Battle_Random, Battle_RandomAccuracy).
#include "rule_answers.h"

// A byte that grows by a step taken from the CPU's timer. The step changes about every 30 ms.
s32 PortRule_RollsByTimer(s32 stream, s32* roll) {
    static u8 sum[2];

    if (!RULE_IS(RNG_GENERATOR, TIMER_ACCUMULATOR)) {
        return FALSE;
    }
    sum[stream] += (u8) ((u16) (osGetCount() / 5577) / 65535.0 * 255.0);
    *roll = sum[stream];
    return TRUE;
}

s32 PortRule_AccuracyRollsApart(void) {
    return !RULE_IS(RNG_CRIT_VS_ACCURACY_STREAMS, NO_ONE_STREAM_FOR_ALL_BATTLE);
}
