// Counter (Battle_Effect_Counter, Battle_DetermineMoveOrder).
#include "rule_answers.h"

// the move Counter judges: the one the foe's move data were loaded from
static s32 JudgedMove(const BattleMonRuntime* foe) {
    s32 move = foe->moveCache.moveId;

    if (move < POUND || move > STRUGGLE) {
        move = foe->usedMove;
    }
    return (move >= POUND && move <= STRUGGLE) ? move : 0;
}

static s32 TypeAccepted(const BattleMonRuntime* foe, s32 move, s32 self_hit) {
    if (RULE_IS(COUNTER_TYPES, ALL_PHYSICAL_MOVES_BY_MOVE_CATEGORY)) {
        return self_hit || !Rules_SpecialByMove(move);
    }
    if (RULE_IS(COUNTER_TYPES, ALL_MOVES_OF_PHYSICAL_TYPES)) {
        return foe->moveCache.type < 0x14;
    }
    return foe->moveCache.type == NORMAL || foe->moveCache.type == FIGHTING;
}

// Whether the foe's move and the last damage can be countered at all
s32 PortRule_CounterAccepts(BattleMonRuntime* user, BattleMonRuntime* foe) {
    s32 side = SideOf(foe);
    s32 move = JudgedMove(foe);
    s32 self_hit = Rules_DamageIsSelfHit() && Rules_DamageSide() == side;

    if (Rules_CounterFindsNothing()) {
        return FALSE;
    }
    if (RULE_IS(COUNTER_ON_OWN_DAMAGE, NO) && Rules_DamageSide() == SideOf(user)) {
        return FALSE;
    }
    if (RULE_IS(COUNTER_LAST_MOVE_OR_DAMAGE_STALE_DAMAGE, NO_ONLY_DAMAGE_TAKEN) &&
        !(Rules_HitThisTurn(side) && Rules_DamageSide() == side && !self_hit)) {
        return FALSE;
    }
    if (RULE_IS(COUNTER_LAST_MOVE_OR_DAMAGE_CALLED_MOVE, NO_COUNTER_FAILS) && Rules_CalledMove(side)) {
        return FALSE;
    }
    if (RULE_IS(COUNTER_AI_SCAN_CLOBBERS_MOVE, IRRELEVANT_COUNTER_FAILS_IF_THE_FOE) && Rules_LostTurn(side)) {
        return FALSE;
    }
    if (self_hit && RULE_IS(COUNTER_COUNTERS_SELF_HIT, NO)) {
        return FALSE;
    }
    // (Night Shade may be stored with no power, so it is asked about first)
    if (!self_hit && move == NIGHT_SHADE && foe->moveCache.type == GHOST) {
        return RULE_IS(COUNTER_FIXED_DAMAGE_NIGHT_SHADE, YES);
    }
    if (foe->moveCache.power == 0) {
        return FALSE;
    }
    if (!self_hit) {
        if (move == BIDE) {
            return !RULE_IS(COUNTER_VS_BIDE_RELEASE, NO);
        }
        if (move == SONICBOOM && foe->moveCache.type == NORMAL) {
            return !RULE_IS(COUNTER_FIXED_DAMAGE_SONICBOOM, NO);
        }
        if (move != 0 && gMoveData[move - 1].effect == EFFECT_OHKO && RULE_IS(COUNTER_FIXED_DAMAGE_OHKO, NONE)) {
            return FALSE;
        }
    }
    return TypeAccepted(foe, move, self_hit);
}

// Counter's damage is ready: whether it lands. effectiveness: the game's, for the text
void PortRule_CounterHitTest(BattleMonRuntime* user, BattleMonRuntime* foe, u8* effectiveness) {
    s32 hidden = foe->immobilizedReason & IMMOBILIZED_SEMI_INVULNERABLE;

    if (RULE_IS(COUNTER_VS_GHOST, NO_GHOST_TYPES_ARE_IMMUNE) && (foe->types[0] == GHOST || foe->types[1] == GHOST)) {
        *effectiveness &= 0x80;
        MarkAttackFailed();
        return;
    }
    if (hidden && RULE_IS(COUNTER_VS_FLY_DIG_AND_SUB, NO_IT_HITS_ANYWAY)) {
        foe->immobilizedReason &= ~IMMOBILIZED_SEMI_INVULNERABLE;
    } else {
        hidden = 0;
    }
    if (!RULE_IS(COUNTER_PRIORITY_ACCURACY_ACCURACY, NEVER_ROLLS_IGNORES_ACCURACY_EVASION)) {
        HandleMoveEffectFlags();
    } else if (foe->immobilizedReason & IMMOBILIZED_SEMI_INVULNERABLE) {
        MarkAttackFailed();
    }
    foe->immobilizedReason |= hidden;
}

static s32 Priority(s32 move) {
    if (move == QUICK_ATTACK || (move == BIDE && RULE_IS(BIDE_PRIORITY, YES_PRIORITY_1))) {
        return 1;
    }
    if (move == COUNTER) {
        return RULE_IS(COUNTER_PRIORITY_ACCURACY_PRIORITY, PRIORITY_5) ? -5 : -1;
    }
    if ((move == ROAR || move == WHIRLWIND || move == TELEPORT) &&
        RULE_IS(COUNTER_PRIORITY_ACCURACY_PRIORITY, PRIORITY_5)) {
        return -6;
    }
    return 0;
}

// Which of the two moves first: 0 or 1. -1: as the game decides it
s32 PortRule_MoveOrder(BattleMonRuntime* first, BattleMonRuntime* second) {
    s32 a = Priority(first->usedMove);
    s32 b = Priority(second->usedMove);

    if (!RULE_IS(BIDE_PRIORITY, YES_PRIORITY_1) && !RULE_IS(COUNTER_PRIORITY_ACCURACY_PRIORITY, PRIORITY_5)) {
        return -1;
    }
    if (a != b) {
        return b > a;
    }
    if (first->modifiedSpeed != second->modifiedSpeed) {
        return second->modifiedSpeed > first->modifiedSpeed;
    }
    return Battle_Random() >= 0x80;
}
