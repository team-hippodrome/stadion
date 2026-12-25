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

// whether Bide also erases the effect of the move that the target has loaded
s32 PortRule_BideErasesTargetsEffect(void) {
    return RULE_IS(BIDE_ZEROES_BOTH_EFFECTS, YES_THE_EFFECT_OF_BOTH_SIDES);
}

// Recover, Softboiled and Rest compare the two bytes of the missing HP wrongly
s32 PortRule_TakesHpForFull(s32 hp, s32 max_hp) {
    return RULE_IS(HEAL_RECOVER_BUG, YES_THEY_FAIL_AT_255_511) && ((max_hp - hp) & 0xFF) == 0xFF;
}

// whether Fly or Dig protects from Transform. Most games look at the wrong side.
s32 PortRule_TransformCannotCopy(BattleMonRuntime* user, BattleMonRuntime* target) {
    if (RULE_IS(SM_TRANSFORM_INVULNERABLE_BUG, NO_IT_FAILS)) {
        return target->immobilizedReason & IMMOBILIZED_SEMI_INVULNERABLE;
    }
    if (RULE_IS(SM_TRANSFORM_INVULNERABLE_BUG, YES_THE_PLAYERS_OWN_FLY) && IsCom(user)) {
        return FALSE;
    }
    return user->immobilizedReason & IMMOBILIZED_SEMI_INVULNERABLE;
}

void PortRule_Transformed(ActivePokemon* user) {
    if (RULE_IS(SM_TRANSFORM_SLOT_RESET, THE_FIRST_SLOT) && !IsCom(&user->state.runtime)) {
        user->state.moveIndex = 0;
        user->state.selectedMoveIndex = 0;
    }
}
