// What single moves do apart from their numbers (move_data.c) and their category (move_category.c).
#include "rule_answers.h"

// Minimize leaves a mark on its user until it leaves. One option wants it only after evasion went up.
#define MINIMIZE_USED 1
#define MINIMIZE_RAISED 2

static u8 sMinimized[2];
// Metronome or Mirror Move, while the move that it called is the user's last one
static u8 sCalledBy[2];
// Whose Substitute took the last damage

static s32 Side(const BattleMonRuntime* mon) {
    return mon == &sActivePokemon[1]->state.runtime;
}

// A Pokémon is sent out
void PortRule_MonEnters(ActivePokemon* pokemon) {
    s32 side = Side(&pokemon->state.runtime);

    sMinimized[side] = 0;
    sCalledBy[side] = 0;
}

// evasion_can_rise: it was not at +6 already
void PortRule_UsedMinimize(BattleMonRuntime* user, s32 evasion_can_rise) {
    sMinimized[Side(user)] |= evasion_can_rise ? MINIMIZE_USED | MINIMIZE_RAISED : MINIMIZE_USED;
}

void PortRule_TransformCopiesMinimize(BattleMonRuntime* user) {
    if (RULE_IS(MOVE_STOMP_MINIMIZE_STOMP_DAMAGE, DOUBLE_ONCE_MINIMIZE_HAS_RAISED_EVASION)) {
        sMinimized[Side(user)] = sMinimized[!Side(user)];
    }
}

static s32 Minimized(const BattleMonRuntime* mon, s32 mark) {
    return (sMinimized[Side(mon)] & mark) != 0;
}

// Stomp's and Body Slam's damage against a minimized target
s32 Rules_MinimizeDamage(BattleMonRuntime* user, BattleMonRuntime* target, s32 damage) {
    s32 move = user->moveCache.moveId;
    s32 doubled = FALSE;

    if (move == STOMP) {
        doubled = (RULE_IS(MOVE_STOMP_MINIMIZE_STOMP_DAMAGE, DOUBLE_ONCE_MINIMIZE_HAS_RAISED_EVASION) &&
                   Minimized(target, MINIMIZE_RAISED)) ||
                  (RULE_IS(MOVE_STOMP_MINIMIZE_STOMP_DAMAGE, DOUBLE_ONCE_MINIMIZE_HAS_BEEN_USED) &&
                   Minimized(target, MINIMIZE_USED));
    } else if (move == BODY_SLAM) {
        doubled = RULE_IS(MOVE_STOMP_MINIMIZE_BODY_SLAM, DOUBLE_DAMAGE_AND_NEVER_MISSES) &&
                  Minimized(target, MINIMIZE_USED);
    }
    if (!doubled) {
        return damage;
    }
    return damage > 0x7FFF ? 0xFFFF : damage * 2;
}

// Whether the move skips the accuracy check
s32 PortRule_NeverMisses(BattleMonRuntime* user, BattleMonRuntime* target) {
    switch (user->moveCache.moveId) {
        case STOMP:
            return RULE_IS(MOVE_STOMP_MINIMIZE_STOMP_ACCURACY, NEVER_MISSES) && Minimized(target, MINIMIZE_USED);
        case BODY_SLAM:
            return RULE_IS(MOVE_STOMP_MINIMIZE_BODY_SLAM, DOUBLE_DAMAGE_AND_NEVER_MISSES) &&
                   Minimized(target, MINIMIZE_USED);
        case STRUGGLE:
            return RULE_IS(MOVE_STRUGGLE, NEVER_MISSES);
        case WHIRLWIND:
            return RULE_IS(MOVEDATA_WHIRLWIND_ACCURACY, NEVER_MISSES);
        default:
            return FALSE;
    }
}

// A new action, not the second turn of a charged move
void Rules_MoveChosen(BattleMonRuntime* user) {
    if (!(user->immobilizedReason & IMMOBILIZED_CHARGING)) {
        sCalledBy[Side(user)] = 0;
    }
}

// Metronome or Mirror Move is about to load the move that it calls
void PortRule_CallsMove(BattleMonRuntime* user) {
    sCalledBy[Side(user)] = user->moveCache.moveId;
}

// whether the last move of a side was called by another
s32 Rules_CalledMove(s32 side) {
    return sCalledBy[side] != 0;
}

// move: the one about to be recorded as the user's last
s32 PortRule_LastMoveRecorded(BattleMonRuntime* user, s32 move) {
    s32 caller = sCalledBy[Side(user)];

    if (caller == 0 || RULE_IS(MOVE_CALLED_MOVE_LEAVES_NO_LAST_MOVE, THE_MOVE_THAT_WAS_CALLED)) {
        return move;
    }
    return RULE_IS(MOVE_CALLED_MOVE_LEAVES_NO_LAST_MOVE, NO_MOVE_AT_ALL) ? 0 : caller;
}

// Mirror Move cannot copy Metronome
s32 PortRule_CannotMirror(s32 move) {
    return RULE_IS(MOVE_CALLED_MOVE_LEAVES_NO_LAST_MOVE, METRONOME_OR_MIRROR_MOVE_ITSELF) && move == METRONOME;
}

// After the crash of a missed kick: what Counter and Bide find of it
s32 PortRule_CrashLeftForCounter(s32 damage) {
    return RULE_IS(MOVE_CRASH_THEN_COUNTER, NO) ? 0 : damage;
}

// The Pokédex's weights in tenths of a kilogram, by species number, MissingNo.'s from Red and Blue last. The game's own
// table is in pounds, which puts four species on the wrong side of a step, and the Japanese game has none.
static const u16 sWeights[] = {
    0, 69, 130, 1000, 85, 190, 905, 90, 225, 855, 29, 99, 320, 32, 100, 295, 18, 300, 395, 35, 185, 20, 380, 69,
    650, 60, 300, 120, 295, 70, 200, 600, 90, 195, 620, 75, 400, 99, 199, 55, 120, 75, 550, 54, 86, 186, 54, 295,
    300, 125, 8, 333, 42, 320, 196, 766, 280, 320, 190, 1550, 124, 200, 540, 195, 565, 480, 195, 705, 1300, 40, 64,
    155, 455, 550, 200, 1050, 3000, 300, 950, 360, 785, 60, 600, 150, 392, 852, 900, 1200, 300, 300, 40, 1325, 1, 1,
    405, 2100, 324, 756, 65, 600, 104, 666, 25, 1200, 65, 450, 498, 502, 655, 10, 95, 1150, 1200, 346, 350, 800, 80,
    250, 150, 390, 345, 800, 545, 560, 406, 300, 445, 550, 884, 100, 2350, 2200, 40, 65, 290, 245, 250, 365, 75,
    350, 115, 405, 590, 4600, 554, 526, 600, 33, 165, 2100, 1220, 40, 15908,
};

// power: the move's own. target NULL: asked before there is one, 0 if the power depends on it
s32 PortRule_MovePower(s32 move, s32 power, const BattleMonRuntime* target) {
    s32 weight;

    if (move != LOW_KICK || !RULE_IS(MOVE_LOW_KICK, 20_TO_120_BY_THE_TARGETS)) {
        return power;
    }
    if (target == NULL) {
        return 0;
    }
    weight = sWeights[target->id];
    return weight < 100 ? 20 : weight < 250 ? 40 : weight < 500 ? 60 : weight < 1000 ? 80 : weight < 2000 ? 100 : 120;
}
