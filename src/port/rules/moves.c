// Single moves (battle_engine_move_mechanics.c).
#include "rule_answers.h"

// Bind and Wrap against a Ghost type
s32 PortRule_TrappingNeedsVulnerableTarget(void) {
    return !RULE_IS(TYPE_IMMUNITY_APPLIES_TO_TRAPPING, HELD);
}

// The move is about to be used: whether the hold begins before the damage. Then only a miss ends it again
// (MarkAttackFailed), and neither an immune target nor a broken Substitute does. The target's recharge turn may be
// gone even after a miss.
s32 PortRule_TrappingStartsBeforeHit(BattleMonRuntime* user, BattleMonRuntime* target) {
    if (user->moveCache.effect != EFFECT_TRAPPING) {
        return FALSE;
    }
    if (RULE_IS(TRAP_RECHARGE_CLEAR_NEEDS_HIT, YES_EVEN_IF_THE_TRAPPING_MOVE)) {
        target->volatileStatusFlags &= ~VOLATILE_STATUS_RECHARGE;
    }
    if (RULE_IS(SUB_TRAPPING, YES_ALWAYS_EVEN_AFTER_THE_SUBSTITUTE) &&
        (target->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE)) {
        return TRUE;
    }
    return !PortRule_TrappingNeedsVulnerableTarget() && user->moveCache.type == NORMAL &&
           (target->types[0] == GHOST || target->types[1] == GHOST);
}

s32 PortRule_TrappingHitCancelsRecharge(void) {
    return !RULE_IS(TRAP_RECHARGE_CLEAR_NEEDS_HIT, NO_NEVER);
}

s32 PortRule_SubstituteStopsTrapping(BattleMonRuntime* target) {
    return RULE_IS(SUB_TRAPPING, NEVER) && (target->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE);
}

// Whether a held Pokémon's switch always ends the turn. Otherwise it does so only if the Pokémon had already lost a
// turn to the hold, or the player opened its menu; the trapping move then starts anew on the newcomer.
s32 PortRule_SwitchAlwaysEndsHoldersTurn(void) {
    return !RULE_IS(TRAP_ON_TARGET_SWITCH, IT_LOSES_ITS_ACTION_REPEATS_IF);
}

s32 PortRule_ChargeTurnIsLastMove(void) {
    return !RULE_IS(CHARGE_SETS_LAST_MOVE, NO_ONLY_THE_RELEASE_TURN_COUNTS);
}

// The critical hit rolled before Counter's damage is replaced: whether its text still appears
s32 PortRule_CounterKeepsCritText(void) {
    return RULE_IS(CRIT_STALE_FLAG_ON_COUNTER, YES);
}

s32 PortRule_TransformBlocksDitto(void) {
    return !RULE_IS(SM_TRANSFORM_DITTO_BLOCK, ALLOWED);
}
