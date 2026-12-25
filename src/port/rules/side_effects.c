// The side effects of attacks: how often they come, and the moves that only some games give one.
#include "rule_answers.h"

static u8 sTriPick; // Tri Attack's pick of this hit: 0 burn, 1 freeze, 2 paralysis

// percent: what this game makes it
s32 PortRule_SideEffectPercent(BattleMonRuntime* user, s32 percent) {
    switch (user->moveCache.moveId) {
        case ACID:
            return (RULE_IS(SEC_STAT_MOVES_ACID, CHANCE_10_PERCENT) || RULE_IS(SEC_STAT_MOVES_ACID, CHANCE_10_PERCENT_SPECIAL_DEFENSE))
                       ? 10
                       : percent;
        case AURORA_BEAM:
            return RULE_IS(SEC_STAT_MOVES_AURORA_BEAM, CHANCE_10_PERCENT) ? 10 : percent;
        case BUBBLEBEAM:
            return RULE_IS(SEC_STAT_MOVES_BUBBLE_BEAM, CHANCE_10_PERCENT) ? 10 : percent;
        case BUBBLE:
            return RULE_IS(SEC_STAT_MOVES_BUBBLE, CHANCE_10_PERCENT) ? 10 : percent;
        case CONSTRICT:
            return RULE_IS(SEC_STAT_MOVES_CONSTRICT, CHANCE_10_PERCENT) ? 10 : percent;
        case PSYCHIC_M:
            return RULE_IS(SEC_STAT_MOVES_PSYCHIC, CHANCE_10_PERCENT) ? 10 : percent;
        case BITE:
            return RULE_IS(SEC_FLINCH_MOVES_BITE, CHANCE_30_PERCENT) ? 30 : percent;
        case LOW_KICK:
            return RULE_IS(SEC_FLINCH_MOVES_LOW_KICK, NEVER_FLINCHES) ? 0 : percent;
        case ROCK_SLIDE:
        case SKY_ATTACK:
            return 30;
        case WATERFALL:
            return 20;
        case FIRE_BLAST:
            return RULE_IS(SEC_FIRE_MOVES_BURN_FIRE_BLAST, CHANCE_10_PERCENT) ? 10 : percent;
        case THUNDER:
            return RULE_IS(SEC_THUNDER_MOVES_PAR_THUNDER, CHANCE_30_PERCENT) ? 30 : percent;
        case POISON_STING:
            return RULE_IS(SEC_POISON_MOVES_POISON_STING, CHANCE_30_PERCENT) ? 30 : percent;
        case SLUDGE:
            return RULE_IS(SEC_POISON_MOVES_SLUDGE, CHANCE_30_PERCENT) ? 30 : percent;
    }
    return percent;
}

// the move has been loaded: a side effect that this game does not give it
void PortRule_AddSideEffect(BattleMonRuntime* user) {
    switch (user->moveCache.moveId) {
        case ROCK_SLIDE:
            if (RULE_IS(SEC_FLINCH_MOVES_ROCK_SLIDE, CHANCE_30_PERCENT)) {
                user->moveCache.effect = EFFECT_FLINCH_30_PERCENT;
            }
            break;
        case WATERFALL:
            if (RULE_IS(SEC_FLINCH_MOVES_WATERFALL, 20_TARGET_FLINCHES)) {
                user->moveCache.effect = EFFECT_FLINCH_30_PERCENT;
            }
            break;
        case SKY_ATTACK: // on the turn it strikes
            if ((user->immobilizedReason & IMMOBILIZED_CHARGING) &&
                RULE_IS(SEC_FLINCH_MOVES_SKY_ATTACK, 30_TARGET_FLINCHES)) {
                user->moveCache.effect = EFFECT_FLINCH_30_PERCENT;
            }
            break;
        case DIZZY_PUNCH:
            if (RULE_IS(SEC_CONFUSION_MOVES_DIZZY_PUNCH, CHANCE_20_PERCENT)) {
                user->moveCache.effect = EFFECT_CONFUSION_10_PERCENT;
            }
            break;
        case TRI_ATTACK:
            if (RULE_IS(SEC_TRI_ATTACK_STATUS, CHANCE_20_PERCENT)) {
                user->moveCache.effect = EFFECT_BURN_30_PERCENT;
            }
            break;
    }
}

s32 PortRule_ConfusionComesUp(BattleMonRuntime* user, s32 roll) {
    if (user->moveCache.moveId == DIZZY_PUNCH) {
        return PortRule_ChanceComesUp(roll, 20);
    }
    return Rules_ConfusionChanceComesUp(roll);
}

// stat: an index of statChanges. There is one Special stat, so Special Defense is that one.
s32 PortRule_DroppedStat(BattleMonRuntime* user, s32 stat) {
    if (user->moveCache.moveId == ACID && RULE_IS(SEC_STAT_MOVES_ACID, CHANCE_10_PERCENT_SPECIAL_DEFENSE)) {
        return EFFECT_SPECIAL_UP1 - EFFECT_ATTACK_UP1;
    }
    return stat;
}

s32 PortRule_IsTriAttack(BattleMonRuntime* user) {
    return user->moveCache.moveId == TRI_ATTACK;
}

// the chance of a status, then which one; returns the effect that gives it, or 0
s32 PortRule_RollTriAttack(void) {
    static const u8 effects[] = { EFFECT_BURN_30_PERCENT, EFFECT_FREEZE_30_PERCENT, EFFECT_PARALYZE_30_PERCENT };
    s32 came_up = PortRule_ChanceComesUp(Battle_Random(), 20);
    s32 roll;

    do {
        roll = Battle_Random();
    } while (roll == 0xFF);
    sTriPick = roll % 3;
    return came_up ? effects[sTriPick] : 0;
}

s32 PortRule_TriAttackThaws(BattleMonRuntime* user) {
    return user->moveCache.moveId == TRI_ATTACK && sTriPick == 0 && RULE_IS(SEC_TRI_ATTACK_THAW, THAWS_ONE_TIME_IN_THREE);
}

// whether the target's type protects it from the status that was picked
s32 PortRule_TriAttackFails(BattleMonRuntime* target, s32 effect) {
    s32 type = effect == EFFECT_BURN_30_PERCENT ? FIRE : ICE;

    if (effect == EFFECT_PARALYZE_30_PERCENT) {
        return PortRule_ParalysisImmune(target);
    }
    if (RULE_IS(SEC_TRI_ATTACK_TYPE, NO_TYPE_IS_PROTECTED)) {
        return FALSE;
    }
    return RULE_IS(SEC_TRI_ATTACK_TYPE, EACH_TYPE_RESISTS_ITS_OWN) &&
           (target->types[0] == type || target->types[1] == type);
}
