// Damage (Battle_ApplyTypeEffectAndSTAB) and the memory of it that Counter and Bide use (sBattleDamage).
#include "rule_answers.h"

s32 PortRule_StruggleHasNoType(void) {
    return !RULE_IS(TYPE_TYPELESS_DAMAGE_STRUGGLE, NORMAL);
}

// whether status moves, charge turns, full paralysis, recharging and sending out a Pokémon forget the last damage
s32 PortRule_LastDamageResetsOften(void) {
    return !RULE_IS(DMG_LAST_DAMAGE_CLEARED_BY_STATUS_MOVES, FEW_MOVES);
}
