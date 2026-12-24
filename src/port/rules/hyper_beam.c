// Hyper Beam: when its user has to recharge. The game sets the flag before the move is even checked for a hit; a hit
// that goes through sets it again. These functions settle the cases between the two.
#include "rule_answers.h"

s32 PortRule_HyperBeamRechargesOnMiss(void) {
    return !RULE_IS(HB_RECHARGE_ON_MISS, NO);
}

s32 PortRule_HyperBeamRechargesOnKnockout(void) {
    return !RULE_IS(HB_RECHARGE_ON_KO, NO);
}

static void SetRecharge(BattleMonRuntime* user, s32 on) {
    if (user->moveCache.effect != EFFECT_HYPER_BEAM) {
        return;
    }
    if (on) {
        user->volatileStatusFlags |= VOLATILE_STATUS_RECHARGE;
    } else {
        user->volatileStatusFlags &= ~VOLATILE_STATUS_RECHARGE;
    }
}

void PortRule_HyperBeamKnockedOut(BattleMonRuntime* user) {
    SetRecharge(user, PortRule_HyperBeamRechargesOnKnockout());
}

// Battle_ApplyDamage, before a broken Substitute cancels the move's effect
void PortRule_HyperBeamBrokeSubstitute(BattleMonRuntime* user) {
    SetRecharge(user, !RULE_IS(HB_RECHARGE_ON_SUB_BREAK, NO));
}
