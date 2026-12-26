// The last damage (sBattleDamage), which Counter and Bide read: what clears it. memory.c has what is kept beside it.
#include "rule_answers.h"

// a turn begins
void Rules_DamageTurn(void) {
    if (RULE_IS(DMG_LAST_DAMAGE_CLEARED_BY_STATUS_MOVES, START_OF_EACH_TURN_AND_EVERY)) {
        sBattleDamage = 0;
    }
}

// after a hit on a Substitute. hp: what the Substitute had
s32 PortRule_DamageAfterSubstitute(s32 damage, s32 hp) {
    if (RULE_IS(DMG_OVERKILL_TRIMMED, HP_REALLY_LOST_AND_0_AFTER)) {
        return 0;
    }
    if (RULE_IS(DMG_OVERKILL_TRIMMED, HP_REALLY_LOST_ALSO_AGAINST) && damage > hp) {
        return hp;
    }
    return damage;
}

// a move's damage is about to be calculated. Stadium 2 does not forget for a status move.
u16 PortRule_DamageBeforeMove(u16 last, s32 power) {
    return (power == 0 && RULE_IS(DMG_LAST_DAMAGE_CLEARED_BY_STATUS_MOVES, START_OF_EACH_TURN_AND_EVERY)) ? last : 0;
}

s32 PortRule_BlockedTurnForgets(void) {
    return RULE_IS(DMG_LAST_DAMAGE_CLEARED_BY_STATUS_MOVES, START_OF_EACH_TURN_AND_EVERY);
}

// a move missed
s32 PortRule_MissKeepsDamage(s32 effect) {
    return effect == 0x2D && RULE_IS(ACC_MISS_ANIMATION_OR_DAMAGE_CALC, 0_EXCEPT_FOR_JUMP_KICK);
}
