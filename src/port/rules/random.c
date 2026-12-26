// Random numbers (Battle_Random, Battle_RandomAccuracy, BattleAI_RandomBelowInclusive).
#include "rule_answers.h"

extern u8 Battle_Random(void);

#define STREAMS 3   // the battle's, the accuracy rolls' and the computer's
#define LIST 10
#define COUNTS_PER_FRAME 781250 // of osGetCount

typedef struct Stream {
    u32 reading;    // stands in for the timer
    u32 frame;      // at the last roll
    u32 state;      // of the generators with one word
    u8 add, sub, carry;
    u8 list[LIST];  // of exchanged numbers
    u8 used;
    u8 sum;
} Stream;

static Stream sStreams[STREAMS];

// The timer as a generator reads it. With the seed and the choices deciding everything, it counts instead.
u32 PortRule_TimerReading(u32 count, s32 stream) {
    if (!RULE_IS(RNG_TIMER_STEPPED, YES_SEED_AND_CHOICES_DECIDE_EVERYTHING)) {
        return count;
    }
    sStreams[stream].reading += 0x9E3779B9;
    return sStreams[stream].reading >> 8;
}

// A battle starts: the timer gives the seed.
void Random_Begin(void) {
    u32 seed = osGetCount();
    // Red, Blue and Yellow draw anew what could be taken for the start of their link's transfer, 0xFD and up
    s32 below = RULE_IS(RNG_GENERATOR, GAME_BOY_TIMER_MIX) ? 0xFD : 255;
    s32 s, i;

    for (s = 0; s < STREAMS; s++) {
        Stream* stream = &sStreams[s];

        stream->reading = seed + s;
        stream->frame = osGetCount() / COUNTS_PER_FRAME;
        stream->state = seed ^ (s * 0x6C078965);
        stream->add = seed >> 8;
        stream->sub = seed >> 16;
        stream->carry = 0;
        stream->used = 0;
        for (i = 0; i < LIST; i++) {
            seed = seed * 0x41C64E6D + 0x3039;
            stream->list[i] = (seed >> 16) % below;
        }
    }
}

// the next of ten numbers; once `turns` of them have been used, each becomes 5n + 1
static u8 FromList(Stream* stream, s32 turns) {
    u8 roll = stream->list[stream->used++];
    s32 i;

    if (stream->used >= turns) {
        stream->used = 0;
        for (i = 0; i < LIST; i++) {
            stream->list[i] = stream->list[i] * 5 + 1;
        }
    }
    return roll;
}

// the hardware divider added to one byte and taken from another, each with the carry of the step before. The divider
// runs on between two rolls, which the clock here doesn't show for rolls of one frame; a loop that waits for a certain
// number would not end.
static u8 FromDivider(Stream* stream, s32 number) {
    u8 divider = PortRule_TimerReading(osGetCount(), number) / 2861; // it counts at 16384 Hz
    s32 sum, difference;

    stream->state = stream->state * 0x41C64E6D + 0x3039;
    divider += stream->state >> 24;
    sum = stream->add + divider + stream->carry;

    stream->add = sum;
    difference = stream->sub - divider - (sum > 0xFF);
    stream->sub = difference;
    stream->carry = difference < 0;
    return stream->add;
}

static void Step(Stream* stream) {
    stream->state = stream->state * 1103515245 + 24691;
}

// a number that every frame moves on as well, whether or not there was a roll
static u8 FromFrames(Stream* stream) {
    u32 frame = osGetCount() / COUNTS_PER_FRAME;

    if (!RULE_IS(RNG_TIMER_STEPPED, YES_SEED_AND_CHOICES_DECIDE_EVERYTHING)) {
        for (; stream->frame != frame; stream->frame = (stream->frame + 1) % (0xFFFFFFFF / COUNTS_PER_FRAME + 1)) {
            Step(stream);
        }
    }
    Step(stream);
    return stream->state >> 16;
}

static s32 ComInBattle(void) {
    return IsCom(&sActivePokemon[0]->state.runtime) || IsCom(&sActivePokemon[1]->state.runtime);
}

// Whether a generator other than the engine's two made the roll.
s32 PortRule_RollsByTimer(s32 stream, s32* roll) {
    Stream* at = &sStreams[stream];

    if (RULE_IS(RNG_GENERATOR, TIMER_ACCUMULATOR)) {
        // a byte that grows by a step taken from the CPU's timer. The step changes about every 30 ms
        at->sum += (u8) ((u16) (PortRule_TimerReading(osGetCount(), stream) / 5577) / 65535.0 * 255.0);
        *roll = at->sum;
    } else if (RULE_IS(RNG_GENERATOR, GAME_BOY_TIMER_MIX)) {
        *roll = ComInBattle() ? FromDivider(at, stream) : FromList(at, LIST - 1);
    } else if (RULE_IS(RNG_GENERATOR, TEN_BYTES_EACH_STEPPING_BY_5N)) {
        *roll = FromList(at, LIST);
    } else if (RULE_IS(RNG_GENERATOR, LINEAR_GENERATOR_STEPPED_EVERY_FRAME)) {
        *roll = FromFrames(at);
    } else if (RULE_IS(RNG_GENERATOR, HIGH_QUALITY_GENERATOR)) {
        u32 z = at->state += 0x9E3779B9;

        z = (z ^ (z >> 16)) * 0x85EBCA6B;
        z = (z ^ (z >> 13)) * 0xC2B2AE35;
        *roll = (z ^ (z >> 16)) >> 24;
    } else {
        return FALSE;
    }
    return TRUE;
}

s32 PortRule_AccuracyRollsApart(void) {
    return !RULE_IS(RNG_CRIT_VS_ACCURACY_STREAMS, NO_ONE_STREAM_FOR_ALL_BATTLE);
}

// whether the computer's choice draws on the battle's numbers, 0 to below_or_equal
s32 PortRule_ComSharesRandom(s32 below_or_equal, s32* roll) {
    if (!RULE_IS(RNG_COM_SEPARATE, YES_ONE_SHARED_GENERATOR)) {
        return FALSE;
    }
    *roll = Battle_Random() % (below_or_equal + 1);
    return TRUE;
}
