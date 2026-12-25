// What single moves do apart from their numbers (move_data.c) and their category (move_category.c).
#include "rule_answers.h"
#include "../../../game/src/gb_save.h" // D_8007596C: height and weight of the species

// Minimize leaves a mark on its user until it leaves. One option wants it only after evasion went up.
#define MINIMIZE_USED 1
#define MINIMIZE_RAISED 2

static u8 sMinimized[2];
// Metronome or Mirror Move, while the move that it called is the user's last one
static u8 sCalledBy[2];
// Whose Substitute took the last damage
static const BattleMonRuntime* sDollTook;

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
s32 PortRule_MinimizeDamage(BattleMonRuntime* user, BattleMonRuntime* target, s32 damage) {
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
void PortRule_ActionStarts(BattleMonRuntime* user) {
    if (!(user->immobilizedReason & IMMOBILIZED_CHARGING)) {
        sCalledBy[Side(user)] = 0;
    }
}

// Metronome or Mirror Move is about to load the move that it calls
void PortRule_CallsMove(BattleMonRuntime* user) {
    sCalledBy[Side(user)] = user->moveCache.moveId;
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

// A turn asleep or frozen
s32 PortRule_LastMoveAfterLostTurn(s32 last_move) {
    return RULE_IS(MOVE_BLOCKED_TURN_CLEARS_LAST_MOVE, ALWAYS_KEPT) ? last_move : 0;
}

void PortRule_DamageLands(const BattleMonRuntime* target) {
    sDollTook = (target->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE) ? target : NULL;
}

// damage: the last one dealt, which Bide adds up
s32 PortRule_BideSees(s32 damage, const BattleMonRuntime* bider) {
    return (RULE_IS(MOVE_BIDE_OVERKILL, NO_ONLY_HITS_ON_THE_POKEMON) && sDollTook == bider) ? 0 : damage;
}

// After the crash of a missed kick: what Counter and Bide find of it
s32 PortRule_CrashLeftForCounter(s32 damage) {
    return RULE_IS(MOVE_CRASH_THEN_COUNTER, NO) ? 0 : damage;
}

// power: the move's own. target NULL: asked before there is one, 0 if the power depends on it
s32 PortRule_MovePower(s32 move, s32 power, const BattleMonRuntime* target) {
    s32 weight; // in tenths of a kilogram

    if (move != LOW_KICK || !RULE_IS(MOVE_LOW_KICK, 20_TO_120_BY_THE_TARGETS)) {
        return power;
    }
    if (target == NULL) {
        return 0;
    }
    // the species table has tenths of a pound
    weight = ((u64)D_8007596C[target->id].unk_02 * 45359237 + 50000000) / 100000000;
    return weight < 100 ? 20 : weight < 250 ? 40 : weight < 500 ? 60 : weight < 1000 ? 80 : weight < 2000 ? 100 : 120;
}
