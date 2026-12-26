// Two-turn moves and rampages: Fly, Dig, Skull Bash, Thrash and Petal Dance.
#include "flow.h"

// Battle_LoadMoveCache
void PortRule_TwoTurnPower(BattleMonRuntime* user) {
    switch (user->moveCache.moveId) {
        case DIG:
            if (RULE_IS(CHARGE_DIG_FLY_POWER_ACC_DIG, 60_POWER)) {
                user->moveCache.power = 60;
            } else if (RULE_IS(CHARGE_DIG_FLY_POWER_ACC_DIG, 80_POWER)) {
                user->moveCache.power = 80;
            }
            break;
        case FLY:
            if (RULE_IS(CHARGE_DIG_FLY_POWER_ACC_FLY, 90_POWER)) {
                user->moveCache.power = 90;
            }
            break;
        case SKULL_BASH:
            if (RULE_IS(CHARGE_SKULL_BASH_POWER, 130_POWER)) {
                user->moveCache.power = 130;
            }
            break;
    }
}

// BattleEffect_TwoTurnMove, the charge turn: Skull Bash raises Defense
void PortRule_ChargeTurn(BattleMonRuntime* user) {
    ActivePokemon* pokemon = sActivePokemon[SideOf(user)];

    if (user->moveCache.moveId != SKULL_BASH || user->statChanges[1] >= 13 ||
        !RULE_IS(CHARGE_SKULL_BASH_DEFENSE_BOOST, 1_DEFENSE_ON_THE_CHARGE_TURN)) {
        return;
    }
    user->statChanges[1]++;
    BattleEffect_ApplyStatStageMultiplier(&user->modifiedDefense, user->unmodifiedDefense, user->statChanges[1]);
    BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(pokemon));
    BATTLE_QUEUE_OFFSET_MESSAGE1(sBattleMessageQueues->buffer[10], 1, 0x93, Battle_GetActiveMonNickname(pokemon));
}

// Battle_CheckMonCanAct: the order of its tests
s32 PortRule_DisableChecksBeforeConfusion(void) {
    return RULE_IS(ORDER_ACTION_BLOCK_ORDER, RECHARGE_SLEEP_OR_FREEZE_FLINCH_DISABLE) ||
           RULE_IS(ORDER_ACTION_BLOCK_ORDER, SLEEP_FREEZE_RECHARGE_FLINCH_DISABLE);
}

// ... but after sleep and freeze
s32 PortRule_RechargeChecksBeforeFlinch(void) {
    return RULE_IS(ORDER_ACTION_BLOCK_ORDER, SLEEP_FREEZE_RECHARGE_FLINCH_DISABLE);
}

s32 PortRule_RechargeChecksFirst(void) {
    return RULE_IS(ORDER_ACTION_BLOCK_ORDER, RECHARGE_SLEEP_FREEZE_FLINCH_CONFUSION) ||
           RULE_IS(ORDER_ACTION_BLOCK_ORDER, RECHARGE_SLEEP_OR_FREEZE_FLINCH_DISABLE);
}

// Battle_CheckMonCanAct, the charged move is disabled
void PortRule_DisabledChargeEnds(BattleMonRuntime* user) {
    if (RULE_IS(CHARGE_DISABLE_MIDCHARGE_CHARGE, TURN_LOST_CHARGE_AND_INVULNERABILITY_BOTH)) {
        user->immobilizedReason &= ~IMMOBILIZED_SEMI_INVULNERABLE;
    }
}

// ProcessBattleTurn: the Pokémon could not move this turn. reason: its immobilizedReason before the checks
void PortRule_TurnLost(BattleMonRuntime* user, s32 reason, s32 slept) {
    if (RULE_IS(CHARGE_INTERRUPTED_BY, ANY_LOST_TURN_INCLUDING_SLEEP_FREEZE) && (reason & IMMOBILIZED_CHARGING)) {
        user->immobilizedReason &= ~(IMMOBILIZED_CHARGING | IMMOBILIZED_SEMI_INVULNERABLE);
    }
    if (!(reason & IMMOBILIZED_THRASHING) ||
        !(RULE_IS(RAMPAGE_INTERRUPT_LOST_TURN, ANY_LOST_TURN_ENDS_IT) ||
          RULE_IS(RAMPAGE_INTERRUPT_LOST_TURN, ANY_LOST_TURN_ENDS_IT_THE_LAST_STILL_CONFUSES))) {
        return;
    }
    user->immobilizedReason &= ~IMMOBILIZED_THRASHING;
    if (RULE_IS(RAMPAGE_INTERRUPT_LOST_TURN, ANY_LOST_TURN_ENDS_IT_THE_LAST_STILL_CONFUSES) && !slept &&
        user->effectTurnsLeft == 1 && !(user->immobilizedReason & IMMOBILIZED_CONFUSED)) {
        user->confusionTurnsLeft = PortRule_RampageConfusion(user, Battle_Random());
        user->immobilizedReason |= IMMOBILIZED_CONFUSED;
    }
}

// ProcessBattleTurn: the move failed
void PortRule_MoveFailed(BattleMonRuntime* user) {
    RuleTrap_MoveFailed();
    if (RULE_IS(RAMPAGE_INTERRUPT_MISS, YES) ||
        (RULE_IS(RAMPAGE_INTERRUPT_MISS, ONLY_AN_IMMUNE_TARGET) && Rules_TargetIsImmune())) {
        user->immobilizedReason &= ~IMMOBILIZED_THRASHING;
    }
}

// BattleEffect_Thrash: how many attacks follow the first
s32 PortRule_RampageTurns(s32 games_own) {
    return RULE_IS(RAMPAGE_DURATION, 2_3_TURNS) ? games_own - 1 : games_own;
}

// a rampage ends, and its user is still confused from something else
s32 Rules_RampageKeepsConfusion(const BattleMonRuntime* user) {
    return (user->immobilizedReason & IMMOBILIZED_CONFUSED) &&
           RULE_IS(RAMPAGE_CONFUSED_OVERWRITES, NO_THE_OLD_CONFUSION_KEEPS);
}

// The counter of the confusion that ends a rampage, from a random byte. user: before that confusion is set
s32 PortRule_RampageConfusion(const BattleMonRuntime* user, s32 roll) {
    if (Rules_RampageKeepsConfusion(user)) {
        return user->confusionTurnsLeft;
    }
    return (roll & (RULE_IS(RAMPAGE_CONFUSION_LENGTH, COUNTER_2_3) ? 1 : 3)) + 2;
}

// Battle_CheckMonCanAct: the move number of a continuing rampage
s32 PortRule_RampageMove(BattleMonRuntime* user) {
    return RULE_IS(RAMPAGE_NAME_SHOWN, PETAL_DANCE) ? user->usedMove : THRASH;
}

// HandleMoveEffectFlags: whether the move reaches a target in the air or underground (it still has to hit)
s32 PortRule_ReachesHidden(BattleMonRuntime* user, BattleMonRuntime* target) {
    if (user->moveCache.moveId == THUNDER) {
        return target->usedMove == FLY && RULE_IS(CHARGE_TOXIC_HITS_DIG_FLY_THUNDER, YES_WITH_NORMAL_DAMAGE);
    }
    if (user->moveCache.moveId == FISSURE) {
        return target->usedMove == DIG && RULE_IS(CHARGE_TOXIC_HITS_DIG_FLY_FISSURE, YES);
    }
    return Rules_HitsHiddenTwice(user, target) || PortRule_AlwaysHits(user);
}

// Earthquake on a Pokémon underground and Gust on one in the air do twice the damage, where they reach it
s32 Rules_HitsHiddenTwice(BattleMonRuntime* user, BattleMonRuntime* target) {
    if (!(target->immobilizedReason & IMMOBILIZED_SEMI_INVULNERABLE)) {
        return FALSE;
    }
    if (user->moveCache.moveId == EARTHQUAKE) {
        return target->usedMove == DIG && RULE_IS(CHARGE_TOXIC_HITS_DIG_FLY_EARTHQUAKE, YES_WITH_DOUBLE_DAMAGE);
    }
    return user->moveCache.moveId == GUST && target->usedMove == FLY &&
           RULE_IS(CHARGE_TOXIC_HITS_DIG_FLY_GUST, YES_WITH_DOUBLE_DAMAGE);
}

s32 PortRule_AlwaysHits(BattleMonRuntime* user) {
    return user->moveCache.moveId == TOXIC && RULE_IS(CHARGE_TOXIC_HITS_DIG_FLY_TOXIC, YES_IF_THE_USER) &&
           (user->types[0] == POISON || user->types[1] == POISON);
}

// Whether the model is still up in the air or underground although its Pokémon no longer is
s32 PortRule_ChargeWasBroken(ActivePokemon* pokemon) {
    s32 hidden = pokemon->state.flags & (ACTIVE_AIRBORNE | ACTIVE_UNDERGROUND);

    if (!hidden) {
        return FALSE;
    }
    if (pokemon->state.replacementState == REPLACEMENT_VOLUNTARY_SWITCH) {
        return !RULE_IS(SW_CAN_SWITCH_WHILE_CHARGING_COM, THE_OPPONENT_FOLLOWS_THE_PLAYERS_RULES);
    }
    return !(pokemon->state.runtime.immobilizedReason & IMMOBILIZED_SEMI_INVULNERABLE) &&
           RULE_IS(CHARGE_INTERRUPTED_BY, ANY_LOST_TURN_INCLUDING_SLEEP_FREEZE);
}
