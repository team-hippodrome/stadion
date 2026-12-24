// Single moves (battle_engine_move_mechanics.c).
#include "rule_answers.h"

// Bind and Wrap against a Ghost type
s32 PortRule_TrappingNeedsVulnerableTarget(void) {
    return !RULE_IS(TYPE_IMMUNITY_APPLIES_TO_TRAPPING, HELD);
}

// whether the hold begins before the damage, which then fails: only a miss ends it again (MarkAttackFailed)
s32 PortRule_TrappingHoldsImmuneTarget(BattleMonRuntime* user, BattleMonRuntime* target) {
    return !PortRule_TrappingNeedsVulnerableTarget() && user->moveCache.effect == EFFECT_TRAPPING &&
           user->moveCache.type == NORMAL && (target->types[0] == GHOST || target->types[1] == GHOST);
}

s32 PortRule_TransformBlocksDitto(void) {
    return !RULE_IS(SM_TRANSFORM_DITTO_BLOCK, ALLOWED);
}
