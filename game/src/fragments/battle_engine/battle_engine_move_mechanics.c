#include <stdio.h>
#include "battle_engine.h"
#include "moves.h"
#include "src/text_system.h"
#include "status.h"
#include "types.h"
#include "StadionPort.h"

/*
 * Move-effect dispatch and runtime mutations. Effect IDs come from gMoveData;
 * the table below is indexed by effect - 1, including unused dispatch slots.
 * //@src/gb_data.c
 * Turn continuations and damage application live in battle_engine_mechanics.c.
 * //@src/fragments/battle_engine/battle_engine_mechanics.c
 */
#define STADIUM 1

typedef void (*MoveEffectCallback)(void);

static const char D_8438DC80[] = "は"
                                 "\n"
                                 "こんらんした";
static const char D_8438DC90[] = "SP %d\n";
static const char D_8438DC98[] = "index %d  step %d\n";
static const char D_8438DCAC[] = "index %d  step %d\n";
static const char D_8438DCC0[] = "index %d\n";
static const char D_8438DCCC[] = "paramStep %d index %d  step %d\n";
static const char D_8438DCEC[] = "\n%%%%%%%%%%%%%%%%%%%%%%%\n";
static const char D_8438DD08[] = "INDEX %d   WARIKOMI %d\n";
static const char D_8438DD20[] = "%%%%%%%%%%%%%%%%%%%%%%%\n\n";
static const char D_8438DD3C[] = "FAIL\n";
static const char D_8438DD44[] = "index %d\n";
static const char D_8438DD50[] = "index %d\n";
static const char D_8438DD5C[] = "FAIL\n";
static const char D_8438DD64[] = "FAIL2\n";
static const char D_8438DD6C[] = "FAIL3\n";
static const char D_8438DD74[] = "offp->count1 %d\n";
static const char D_8438DD88[] = "\n\n";
static const char D_8438DD8C[] = "******** spAttackMain ********\n";
static const char D_8438DDAC[] = "!!!! SPATTACK Num %d!!!!\n";
static const char D_8438DDC8[] = "******** spAttackMainEnd ********\n";

static char* D_8438AE50 = D_8438DC80;
static MoveEffectCallback sMoveEffectHandlers[] = {
    BattleEffect_Sleep,
    BattleEffect_Poison,
    BattleEffect_DrainHP,
    BattleEffect_SecondaryStatusChance,
    BattleEffect_SecondaryStatusChance,
    BattleEffect_SecondaryStatusChance,
    BattleEffect_Explosion,
    BattleEffect_DrainHP,
    NULL,
    BattleEffect_RaiseOwnStat,
    BattleEffect_RaiseOwnStat,
    BattleEffect_RaiseOwnStat,
    BattleEffect_RaiseOwnStat,
    BattleEffect_RaiseOwnStat,
    BattleEffect_RaiseOwnStat,
    BattleEffect_PayDay,
    NULL,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_Conversion,
    BattleEffect_Haze,
    BattleEffect_Bide,
    BattleEffect_Thrash,
    BattleEffect_WildBattleOnlyMoves,
    BattleEffect_MultiHit,
    BattleEffect_MultiHit,
    BattleEffect_Flinch,
    BattleEffect_Sleep,
    BattleEffect_Poison,
    BattleEffect_SecondaryStatusChance,
    BattleEffect_SecondaryStatusChance,
    BattleEffect_SecondaryStatusChance,
    BattleEffect_Flinch,
    BattleEffect_OHKO,
    BattleEffect_TwoTurnMove,
    NULL,
    NULL,
    BattleEffect_Trap,
    BattleEffect_TwoTurnMove,
    BattleEffect_MultiHit,
    NULL,
    BattleEffect_Mist,
    BattleEffect_FocusEnergy,
    BattleEffect_Recoil,
    BattleEffect_Confuse,
    BattleEffect_RaiseOwnStat,
    BattleEffect_RaiseOwnStat,
    BattleEffect_RaiseOwnStat,
    BattleEffect_RaiseOwnStat,
    BattleEffect_RaiseOwnStat,
    BattleEffect_RaiseOwnStat,
    BattleEffect_Heal,
    BattleEffect_Transform,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_ReflectLightScreen,
    BattleEffect_ReflectLightScreen,
    BattleEffect_Poison,
    BattleEffect_Paralyze,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_LowerStat,
    BattleEffect_ConfuseChance,
    BattleEffect_MultiHit,
    NULL,
    BattleEffect_Substitute,
    BattleEffect_Recharge,
    BattleEffect_Rage,
    BattleEffect_Mimic,
    NULL,
    BattleEffect_LeechSeed,
    BattleEffect_Splash,
    BattleEffect_Disable,
    PortEnh_HealBellEffect, // PORT: was NULL; effect 0x57, Heal Bell (src/port/enhancements/heal_bell.c)
};

/* Rebuild one modified stat from its base value and 1-based stage, clamped to 1-999. */
u16 BattleEffect_ApplyStatStageMultiplier(u16* stat_ptr, u16 base_stat, u8 stat_stage) {
    *stat_ptr = PortRule_Staged(base_stat, stat_stage); // PORT: battle rules (the stage table and the limit)

    return *stat_ptr;
}

/* Apply a sleep duration, checking the sleep clause and the target's recharge state. */
void BattleEffect_Sleep(void) {
    s32 was_recharging;
    s32 port_clause; // PORT: battle rules
    s32 sleep_turns;

    if (PortRule_PowderStopped()) { return; } // PORT: battle rules

    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_TARGET_STATUS;
    was_recharging = sBattleTarget->volatileStatusFlags & VOLATILE_STATUS_RECHARGE;
    if (!PortRule_SleepKeepsRecharge()) { // PORT: battle rules
        sBattleTarget->volatileStatusFlags &= ~VOLATILE_STATUS_RECHARGE;
    }

    if ((was_recharging == 0) || !PortRule_SleepAlwaysHitsRecharging()) { // PORT: battle rules
        if (PortRule_SleepRollsHitFirst()) { // PORT: battle rules
            HandleMoveEffectFlags();
            if (sBattleMoveFailed != 0) {
                goto port_failed;
            }
        }
        if (sBattleTarget->pendingStatusCondition & STATUS_SLEEP_MASK) {
            sConfused = 0;
            BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
            BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x80, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
            return;
        }

        if (sBattleTarget->pendingStatusCondition == 0) {
            if (!PortRule_SleepRollsHitFirst()) { // PORT: battle rules
                HandleMoveEffectFlags();
            }
            // clang-format off
            // Retail scheduling needs the condition and its goto on one line.
            if ((sBattleMoveFailed == 0) && ((Battle_SleepClauseInEffect(sActivePokemon[!sBattleScene.scene->actingSide]) == 0) || !PortRule_SleepClause())) { goto block_9; } // PORT: battle rules
            // clang-format on
        }
    port_failed:
        port_clause = sBattleMoveFailed == 0 && sBattleTarget->pendingStatusCondition == 0; // PORT: battle rules
        sBattleDamage = 0;
        sBattleMoveFailed = 1;
        sConfused = 0;
        BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x7F, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        PortRule_ClauseText(port_clause); // PORT: battle rules
        return;
    }

block_9:
    if ((Battle_SleepClauseInEffect(sActivePokemon[!sBattleScene.scene->actingSide]) != 0) &&
        PortRule_SleepClause()) { // PORT: battle rules
        sConfused = 0;
        BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x7F, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        PortRule_ClauseText(TRUE); // PORT: battle rules
        if ((was_recharging != 0) && PortRule_SleepClauseKeepsRecharge()) { // PORT: battle rules
            sBattleTarget->volatileStatusFlags |= VOLATILE_STATUS_RECHARGE;
        }
    } else {
        do {
            // PORT: battle rules, Showdown replay
            sleep_turns = PortRule_SleepRoll(PortReplay_Roll(PORT_REPLAY_ROLL_LONG, Battle_Random()));
        } while (sleep_turns == 0);
        sBattleMoveFailed = 0;
        sBattleTarget->pendingStatusCondition = PortRule_SleepCounter(sBattleTarget, sleep_turns); // PORT: battle rules
        PortRule_SleptByMove(sBattleTarget, sActivePokemon[!sBattleScene.scene->actingSide]->state.rosterIndex + // PORT: battle rules
                                                sActivePokemon[!sBattleScene.scene->actingSide]->state.teamMemberIndex * 3);
        PortEnh_SleepClauseSleepLanded(sActivePokemon[!sBattleScene.scene->actingSide]); // PORT: (sleep_clause.c)
        PortRule_SleepClauseSleepLanded(sActivePokemon[!sBattleScene.scene->actingSide]); // PORT: battle rules
        BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x7E, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
    }
}

/* Apply poison or Toxic, or roll the secondary poison chance of a damaging move. */
void BattleEffect_Poison(void) {
    char* buffer = sBattleMessageQueues->buffer[1];

    if (PortRule_PowderStopped()) { return; } // PORT: battle rules

    if (!(sBattleTarget->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE) &&
        !PortRule_SteelStopsPoison(sBattleUser->moveCache.moveId, sBattleTarget) && // PORT: battle rules
        (sBattleTarget->pendingStatusCondition == 0) && (sBattleTarget->types[0] != POISON) &&
        (sBattleTarget->types[1] != POISON)) {
        switch (sBattleUser->moveCache.effect) {
            case EFFECT_POISON_20_PERCENT:
                if (sBattleScene.scene->moveEffectKind != MOVE_PRESENTATION_MULTI_HIT) {
                    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_NORMAL;
                    buffer = sBattleMessageQueues->buffer[7];
                } else {
                    buffer = sBattleMessageQueues->buffer[11];
                }

                if (!PortRule_ChanceComesUp(PortReplay_Roll(PORT_REPLAY_ROLL_SIDE_EFFECT, Battle_Random()), PortRule_SideEffectPercent(sBattleUser, 20))) { // PORT: battle rules, replay
                    return;
                }
                break;

            case EFFECT_POISON_40_PERCENT:
                sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_NORMAL;
                buffer = sBattleMessageQueues->buffer[7];
                if (!PortRule_ChanceComesUp(PortReplay_Roll(PORT_REPLAY_ROLL_SIDE_EFFECT, Battle_Random()), PortRule_SideEffectPercent(sBattleUser, 40))) { // PORT: battle rules, replay
                    return;
                }
                break;

            default:
                sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_TARGET_STATUS;
                sTypeEffectiveness = 0xA;
                HandleMoveEffectFlags();
                if (sBattleMoveFailed != 0) {
                    BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
                    BATTLE_QUEUE_MESSAGE1(buffer, -0x7D, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
                    return;
                }
                break;
        }

        sBattleTarget->pendingStatusCondition |= STATUS_POISON;
        if (sBattleUser->moveCache.moveId == TOXIC) {
            sBattleTarget->uniqueStatusFlags |= UNIQUE_STATUS_TOXIC;
            sBattleTarget->toxicCounter = 0;
            BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
            BATTLE_QUEUE_MESSAGE1(buffer, -0x7C, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        } else {
            BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
            BATTLE_QUEUE_MESSAGE1(buffer, -0x7B, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        }
    } else if (sBattleUser->moveCache.effect == EFFECT_POISON) {
        if (sBattleScene.scene->moveEffectKind != MOVE_PRESENTATION_MULTI_HIT) {
            sBattleMoveFailed = 1;
            sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_TARGET_STATUS;
            sConfused = 0;
        }
        BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        BATTLE_QUEUE_MESSAGE1(buffer, -0x7A, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
    }
}

/* Restore half the dealt damage, at least one HP, for draining moves and Dream Eater. */
void BattleEffect_DrainHP(void) {
    s32 port_full = PortRule_DrainedDamage(sBattleUser, sBattleDamage); // PORT: battle rules
    s32 port_heal;

    sBattleDamage = PortRule_DrainHalf(port_full); // PORT: battle rules: half, at least 1
    PortRule_Drained(sBattleTarget, port_full, sBattleDamage); // PORT: battle rules
    port_heal = PortRule_DrainHeal(sBattleUser, port_full, sBattleDamage); // PORT: battle rules

    if (sBattleUser->maxHp < sBattleUser->displayHp + port_heal) {
        sBattleUser->displayHp = sBattleUser->maxHp;
    } else {
        sBattleUser->displayHp += port_heal;
    }

    if (sBattleUser->moveCache.effect == EFFECT_DREAM_EATER) {
        BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[7], -0x79, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
    } else {
        BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[7], -0x78, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
    }
}

/* Faint the user of Explosion/Self-Destruct and clear its major status and Leech Seed. */
void BattleEffect_Explosion(void) {
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_EXPLOSION;
    sBattleUser->displayHp = 0;
    sBattleUser->pendingStatusCondition = 0;
    sBattleUser->volatileStatusFlags &= ~VOLATILE_STATUS_LEECH_SEED;
}

/* Roll burn/freeze/paralysis, or thaw a frozen target hit by a Fire-type move. */
void BattleEffect_SecondaryStatusChance(void) {
    BattleMonRuntime* runtime = &sActivePokemon[!sBattleScene.scene->actingSide]->state.runtime;
    ActivePokemonState* state = &sActivePokemon[!sBattleScene.scene->actingSide]->state;
    s32 port_effect;
    s32 port_tri = 0;

    if (sBattleTarget->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE) {
        return;
    }
    port_effect = sBattleUser->moveCache.effect; // PORT: battle rules
    if (PortRule_IsTriAttack(sBattleUser)) { // PORT: battle rules
        port_tri = PortRule_RollTriAttack(); // PORT: battle rules
    }

    if (sBattleTarget->pendingStatusCondition != 0) {
        if ((sBattleTarget->pendingStatusCondition & STATUS_FREEZE) &&
            ((sBattleUser->moveCache.type == FIRE) || PortRule_TriAttackThaws(sBattleUser))) { // PORT: battle rules
            sBattleTarget->pendingStatusCondition = 0;
            if (PortRule_ThawedUsesStoredMove(runtime)) { // PORT: battle rules
            } else if (state->moveIndex != 4) {
                runtime->usedMove = runtime->moves[state->selectedMoveIndex];
            } else {
                state->moveIndex = 0;
                state->selectedMoveIndex = 0;
                runtime->usedMove = STRUGGLE;
            }
            BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
            // The Ice melted!
            BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x77, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        }
        return;
    }

    if (PortRule_IsTriAttack(sBattleUser) || // PORT: battle rules
        !PortRule_TypeStopsSideStatus(sBattleUser->moveCache.effect, sBattleUser->moveCache.type, sBattleTarget)) {
        if (PortRule_IsTriAttack(sBattleUser)) { // PORT: battle rules
            if ((port_tri == 0) || PortRule_TriAttackFails(sBattleTarget, port_tri)) { // PORT: battle rules
                return;
            }
            port_effect = port_tri;
        } else if ((sBattleUser->moveCache.effect < 7) ||
            (PortRule_BlizzardFreezesRarely() && (sBattleUser->moveCache.moveId == BLIZZARD))) { // PORT: battle rules
            if (!PortRule_ChanceComesUp(PortReplay_Roll(PORT_REPLAY_ROLL_SIDE_EFFECT, Battle_Random()), PortRule_SideEffectPercent(sBattleUser, 10))) { // PORT: battle rules, replay
                return;
            }
        } else if (!PortRule_ChanceComesUp(PortReplay_Roll(PORT_REPLAY_ROLL_SIDE_EFFECT, Battle_Random()), PortRule_SideEffectPercent(sBattleUser, 30))) { // PORT: battle rules, replay
            return;
        }

        switch (port_effect) { // PORT: battle rules (Tri Attack's pick)
            case EFFECT_BURN_10_PERCENT:
            case EFFECT_BURN_30_PERCENT:
                sBattleTarget->pendingStatusCondition = STATUS_BURN;
                ApplyBurnAttackCut(sActivePokemon[!sBattleScene.scene->actingSide]);
                BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
                BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[7], -0x76, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
                PortRule_SideEffectStatus(!sBattleScene.scene->actingSide); // PORT: battle rules
                break;

            case EFFECT_FREEZE_10_PERCENT:
            case EFFECT_FREEZE_30_PERCENT:
                // PORT: harder Vs. Mewtwo's Mewtwo cannot be frozen (src/port/enhancements/harder_mewtwo.c)
                if ((!PortRule_FreezeClause() || // PORT: battle rules
                     Battle_FreezeClauseInEffect(sActivePokemon[!sBattleScene.scene->actingSide]) == 0) &&
                    !PortEnh_MewtwoFreezeImmune(sActivePokemon[!sBattleScene.scene->actingSide])) {
                    if (PortRule_FreezingCancelsRecharge(sBattleTarget)) { // PORT: battle rules
                        sBattleTarget->volatileStatusFlags &= ~VOLATILE_STATUS_RECHARGE;
                    }
                    sBattleTarget->pendingStatusCondition = STATUS_FREEZE;
                    BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
                    BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[7], -0x75, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
                    PortRule_SideEffectStatus(!sBattleScene.scene->actingSide); // PORT: battle rules
                }
                break;

            case EFFECT_PARALYZE_10_PERCENT:
            case EFFECT_PARALYZE_30_PERCENT:
                if (PortRule_ParalysisImmune(sBattleTarget)) { // PORT: battle rules
                    break;
                }
                sBattleTarget->pendingStatusCondition = STATUS_PARALYSIS;
                ApplyParalysisSpeedCut(sActivePokemon[!sBattleScene.scene->actingSide]);
                BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
                BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[7], -0x74, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
                PortRule_SideEffectStatus(!sBattleScene.scene->actingSide); // PORT: battle rules
                break;
        }
    }
}

/* Apply the Rage follow-up stat boost, using its separate message queue. */
void BattleEffect_ApplyStatBoost(void) {
    s32 attack_modified;
    s32 speed_modified;
    s32 move_effect_index;
    s32 increase_amount;
    s32 port_stage;
    u16* stat_value;
    u16* unmodified_stat_value;

    sBattleScene.scene->rageFollowupPhase = BATTLE_PHASE_RAGE;

    increase_amount = 1;
    move_effect_index = sBattleUser->moveCache.effect - EFFECT_ATTACK_UP1;
    if (move_effect_index >= (EFFECT_ATTACK_UP1 - 2)) {
        increase_amount = 2;
        move_effect_index -= (EFFECT_ATTACK_UP2 - EFFECT_ATTACK_UP1);
    }

    port_stage = sBattleUser->statChanges[move_effect_index]; // PORT: battle rules
    if (sBattleUser->statChanges[move_effect_index] != 13) {
        sBattleUser->statChanges[move_effect_index] += increase_amount;
        if (sBattleUser->statChanges[move_effect_index] >= 14) {
            //! bug The original code clamps increase_amount's entry instead of move_effect_index's.
            sBattleUser->statChanges[increase_amount] = 13;
        }

        speed_modified = 0;
        attack_modified = 0;

        if (move_effect_index < 4) {
            switch (move_effect_index) {
                case 0:
                    unmodified_stat_value = &sBattleUser->unmodifiedAttack;
                    stat_value = &sBattleUser->modifiedAttack;
                    attack_modified = 1;
                    break;

                case 1:
                    unmodified_stat_value = &sBattleUser->unmodifiedDefense;
                    stat_value = &sBattleUser->modifiedDefense;
                    break;

                case 2:
                    unmodified_stat_value = &sBattleUser->unmodifiedSpeed;
                    stat_value = &sBattleUser->modifiedSpeed;
                    speed_modified = 1;
                    break;

                case 3:
                    unmodified_stat_value = &sBattleUser->unmodifiedSpecial;
                    stat_value = &sBattleUser->modifiedSpecial;
                    break;
            }

            if (!PortRule_StatStuck(*stat_value, 999)) { // PORT: battle rules
                *stat_value = PortRule_Staged(*unmodified_stat_value, sBattleUser->statChanges[move_effect_index]); // PORT: battle rules
                if (*stat_value > PortRule_StatLimit()) { // PORT: battle rules
                    *stat_value = PortRule_StatLimit();
                }
            } else {
                sBattleUser->statChanges[move_effect_index] =
                    PortRule_StageAtStatLimit(sBattleUser->statChanges[move_effect_index], port_stage); // PORT: battle rules
                goto nothing_happens;
            }
        }

        if (sBattleUser->moveCache.moveId == MINIMIZE) {
            sBattleUser->scaleResize = 1;
        }

        if (increase_amount == 2) {
            BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
            BATTLE_QUEUE_OFFSET_MESSAGE1(sBattleMessageQueues->buffer[10], move_effect_index, 0x8D, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        } else {
            BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
            BATTLE_QUEUE_OFFSET_MESSAGE1(sBattleMessageQueues->buffer[10], move_effect_index, 0x93, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        }

        if (PortRule_RaiseRepeatsParalysisCut(speed_modified, move_effect_index, 1)) { // PORT: battle rules
            ApplyParalysisSpeedCut(sActivePokemon[!sBattleScene.scene->actingSide]);
        }

        if (PortRule_RaiseRepeatsBurnCut(attack_modified, move_effect_index, 1)) { // PORT: battle rules
            ApplyBurnAttackCut(sActivePokemon[!sBattleScene.scene->actingSide]);
        }
        PortRule_StatRaised(sActivePokemon[!sBattleScene.scene->actingSide], sActivePokemon[sBattleScene.scene->actingSide], move_effect_index, 1); // PORT: battle rules
    } else {
    nothing_happens:
        // Nothing Happened!
        BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[10], -0x67);
    }
}

/* Raise the user's selected stat stage, update its value and reapply status penalties. */
void BattleEffect_RaiseOwnStat(void) {
    s32 attack_modified;
    s32 speed_modified;
    s32 move_effect_index;
    s32 increase_amount;
    s32 port_stage;
    u16* modified_stat_value;
    u16* unmodified_stat_value;

    if (sBattleUser->moveCache.moveId == WITHDRAW) {
        sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_WITHDRAW;
    } else {
        sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_SELF_TARGET;
    }
    if (PortRule_Grew(sBattleUser)) { return; } // PORT: battle rules

    increase_amount = 1;
    move_effect_index = sBattleUser->moveCache.effect - EFFECT_ATTACK_UP1;
    if (move_effect_index >= (EFFECT_ATTACK_UP1 - 2)) {
        increase_amount = 2;
        move_effect_index -= (EFFECT_ATTACK_UP2 - EFFECT_ATTACK_UP1);
    }
    increase_amount = PortRule_OwnStages(sBattleUser->moveCache.moveId, increase_amount); // PORT: battle rules

    move_effect_index = PortRule_ChangedStat(sBattleUser, move_effect_index, sBattleUser->moveCache.moveId, 13); // PORT: battle rules
    port_stage = sBattleUser->statChanges[move_effect_index]; // PORT: battle rules
    if (sBattleUser->moveCache.moveId == MINIMIZE) {
        PortRule_UsedMinimize(sBattleUser, port_stage != 13); // PORT: battle rules
    }
    if (sBattleUser->statChanges[move_effect_index] != 13) {
        sBattleUser->statChanges[move_effect_index] += increase_amount;
        if (sBattleUser->statChanges[move_effect_index] >= 14) {
            sBattleUser->statChanges[move_effect_index] = 13;
        }

        speed_modified = 0;
        attack_modified = 0;

        if (move_effect_index < 4) {
            switch (move_effect_index) {
                case 0:
                    unmodified_stat_value = &sBattleUser->unmodifiedAttack;
                    modified_stat_value = &sBattleUser->modifiedAttack;
                    attack_modified = 1;
                    break;

                case 1:
                    unmodified_stat_value = &sBattleUser->unmodifiedDefense;
                    modified_stat_value = &sBattleUser->modifiedDefense;
                    break;

                case 2:
                    unmodified_stat_value = &sBattleUser->unmodifiedSpeed;
                    modified_stat_value = &sBattleUser->modifiedSpeed;
                    speed_modified = 1;
                    break;

                case 3:
                    unmodified_stat_value = &sBattleUser->unmodifiedSpecial;
                    modified_stat_value = &sBattleUser->modifiedSpecial;
                    break;
            }

            if (!PortRule_StatStuck(*modified_stat_value, 999)) { // PORT: battle rules
                *modified_stat_value = PortRule_Staged(*unmodified_stat_value, sBattleUser->statChanges[move_effect_index]); // PORT: battle rules
                if (*modified_stat_value > PortRule_StatLimit()) { // PORT: battle rules
                    *modified_stat_value = PortRule_StatLimit();
                }
            } else {
                sBattleUser->statChanges[move_effect_index] =
                    PortRule_StageAtStatLimit(sBattleUser->statChanges[move_effect_index], port_stage); // PORT: battle rules
                goto nothing_happened;
            }
        }

        PortRule_SpDefFollows(sBattleUser, move_effect_index, sBattleUser->moveCache.moveId, port_stage); // PORT: battle rules
        move_effect_index = PortRule_StatMessage(move_effect_index); // PORT: battle rules

        if (sBattleUser->moveCache.moveId == MINIMIZE) {
            sBattleUser->scaleResize = 1;
        }

        if (increase_amount == 2) {
            BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
            BATTLE_QUEUE_OFFSET_MESSAGE1(sBattleMessageQueues->buffer[1], move_effect_index, 0x8D, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
        } else {
            BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
            BATTLE_QUEUE_OFFSET_MESSAGE1(sBattleMessageQueues->buffer[1], move_effect_index, 0x93, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
        }

        if (PortRule_RaiseRepeatsParalysisCut(speed_modified, move_effect_index, 0)) { // PORT: battle rules
            ApplyParalysisSpeedCut(sActivePokemon[sBattleScene.scene->actingSide]);
        }

        if (PortRule_RaiseRepeatsBurnCut(attack_modified, move_effect_index, 0)) { // PORT: battle rules
            ApplyBurnAttackCut(sActivePokemon[sBattleScene.scene->actingSide]);
        }
        PortRule_StatRaised(sActivePokemon[sBattleScene.scene->actingSide], sActivePokemon[!sBattleScene.scene->actingSide], move_effect_index, 0); // PORT: battle rules
    } else {
    nothing_happened:
        sStatCanBeChangedFurther = 0;
        // Nothing Happened!
        BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x67);
    }
}

/* Lower a target stat directly or by secondary-effect chance, with stage/value limits. */
void BattleEffect_LowerStat(void) {
    s32 attack_modified;
    s32 speed_modified;
    s32 move_effect_index;
    s32 amount;
    s32 port_stage;
    u16* modified_stat_value;
    u16* unmodified_stat_value;

    if (sBattleUser->moveCache.effect < EFFECT_ATTACK_DOWN_33_PERCENT) {
        sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_TARGET_STAT_DROP;
    } else {
        sBattleScene.scene->hitReactionKind = BATTLE_HIT_REACTION_SECONDARY;
    }

    if (PortRule_ComStatDropFails(sBattleUser)) { // PORT: battle rules
        goto move_failed;
    }

    if ((sBattleTarget->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE) &&
        !PortRule_SoundPassesSubstitute(sBattleUser)) { // PORT: battle rules
        goto move_failed;
    }

    move_effect_index = sBattleUser->moveCache.effect;
    amount = 1;

    if (move_effect_index >= EFFECT_ATTACK_DOWN_33_PERCENT) {
        if (PortRule_ChanceComesUp(PortReplay_Roll(PORT_REPLAY_ROLL_SIDE_EFFECT, Battle_Random()), PortRule_SideEffectPercent(sBattleUser, 33))) { // PORT: battle rules, replay
            move_effect_index -= EFFECT_ATTACK_DOWN_33_PERCENT;
            move_effect_index = PortRule_DroppedStat(sBattleUser, move_effect_index); // PORT: battle rules
            goto side_effect;
        }
    } else {
        HandleMoveEffectFlags();

        if (sBattleMoveFailed != 0) {
            goto move_failed;
        }

        if (sBattleTarget->immobilizedReason & IMMOBILIZED_SEMI_INVULNERABLE) {
            goto move_failed;
        }

        move_effect_index -= EFFECT_ATTACK_DOWN1;
        if (move_effect_index >= (EFFECT_ATTACK_UP1 - 1)) {
            amount = 2;
            move_effect_index -= (EFFECT_ATTACK_UP2 - EFFECT_ATTACK_UP1);
        }

    side_effect:
        if (PortRule_MistStopsSideEffect(sBattleTarget)) { goto move_failed; } // PORT: battle rules
        amount = PortRule_DropStages(sBattleUser->moveCache.moveId, amount); // PORT: battle rules
        move_effect_index = PortRule_ChangedStat(sBattleTarget, move_effect_index, sBattleUser->moveCache.moveId, 1); // PORT: battle rules
        port_stage = sBattleTarget->statChanges[move_effect_index]; // PORT: battle rules
        if (sBattleTarget->statChanges[move_effect_index] != 1) {
            sBattleTarget->statChanges[move_effect_index] -= amount;
            if (sBattleTarget->statChanges[move_effect_index] <= 0) {
                sBattleTarget->statChanges[move_effect_index] = 1;
            }

            speed_modified = 0;
            attack_modified = 0;

            if (move_effect_index < 4) {
                switch (move_effect_index) {
                    case 0:
                        attack_modified = 1;
                        unmodified_stat_value = &sBattleTarget->unmodifiedAttack;
                        modified_stat_value = &sBattleTarget->modifiedAttack;
                        break;

                    case 1:
                        unmodified_stat_value = &sBattleTarget->unmodifiedDefense;
                        modified_stat_value = &sBattleTarget->modifiedDefense;
                        break;

                    case 2:
                        speed_modified = 1;
                        unmodified_stat_value = &sBattleTarget->unmodifiedSpeed;
                        modified_stat_value = &sBattleTarget->modifiedSpeed;
                        break;

                    case 3:
                        unmodified_stat_value = &sBattleTarget->unmodifiedSpecial;
                        modified_stat_value = &sBattleTarget->modifiedSpecial;
                        break;
                }

                if (!PortRule_StatStuck(*modified_stat_value, 1)) { // PORT: battle rules
                    *modified_stat_value = PortRule_LoweredStat(*unmodified_stat_value, sBattleTarget->statChanges[move_effect_index]); // PORT: battle rules
                    if (*modified_stat_value == 0) {
                        *modified_stat_value = 1;
                    }
                } else {
                    sBattleTarget->statChanges[move_effect_index] =
                        PortRule_StageAtStatLimit(sBattleTarget->statChanges[move_effect_index], port_stage); // PORT: battle rules
                    goto nothing_happened;
                }
            }

            PortRule_SpDefFollows(sBattleTarget, move_effect_index, sBattleUser->moveCache.moveId, port_stage); // PORT: battle rules
            move_effect_index = PortRule_StatMessage(move_effect_index); // PORT: battle rules
            if (amount == 2) {
                BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
                BATTLE_QUEUE_OFFSET_MESSAGE1(sBattleMessageQueues->buffer[7], move_effect_index, 0x9A, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
            } else {
                BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
                BATTLE_QUEUE_OFFSET_MESSAGE1(sBattleMessageQueues->buffer[7], move_effect_index, 0xA0, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
            }

            PortRule_StatLowered(sActivePokemon[!sBattleScene.scene->actingSide]); // PORT: battle rules
            if (PortRule_DropRepeatsParalysisCut(speed_modified, move_effect_index)) { // PORT: battle rules
                ApplyParalysisSpeedCut(sActivePokemon[!sBattleScene.scene->actingSide]);
            }

            if (PortRule_DropRepeatsBurnCut(attack_modified, move_effect_index)) { // PORT: battle rules
                ApplyBurnAttackCut(sActivePokemon[!sBattleScene.scene->actingSide]);
            }
            return;
        }
    }

nothing_happened:
    if (sBattleUser->moveCache.effect < EFFECT_ATTACK_DOWN_33_PERCENT) {
        sConfused = 0;
        sStatCanBeChangedFurther = 0;
        // Nothing happened!
        BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x5A);
        return;
    }

move_failed:
    if (sBattleUser->moveCache.effect < EFFECT_ATTACK_DOWN_33_PERCENT) {
        sConfused = 0;
        sStatCanBeChangedFurther = 0;
        if (D_843C4DA9 == 0) {
            // But, it failed!
            BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x59);
        }
    } else {
        sStatCanBeChangedFurther = 0;
    }
}

/* Start Bide with a cleared damage accumulator and a two- or three-turn duration. */
void BattleEffect_Bide(void) {
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_BIDE;
    sBattleUser->moveCache.effect = 0;
    sBattleUser->immobilizedReason |= IMMOBILIZED_BIDING;
    sBattleUser->effectCounter = 0;
    sBattleUser->effectTurnsLeft = (PortReplay_Roll(PORT_REPLAY_ROLL_LONG, Battle_Random()) & 1) + 2; // PORT: Showdown replay
    sBattleUser->effectTurnsLeft = PortRule_BideTurns(sBattleUser->effectTurnsLeft); // PORT: battle rules
    PortRule_BideStarts(sBattleUser); // PORT: battle rules
    if (PortRule_BideErasesTargetsEffect()) { // PORT: battle rules
        sBattleTarget->moveCache.effect = 0;
    }
}

/* Lock Thrash/Petal Dance into a two- or three-turn continuation. */
void BattleEffect_Thrash(void) {
    sBattleUser->moveCache.effect = 0;
    sBattleUser->immobilizedReason |= IMMOBILIZED_THRASHING;
    sBattleUser->effectTurnsLeft = (PortReplay_Roll(PORT_REPLAY_ROLL_LONG, Battle_Random()) & 1) + 2; // PORT: Showdown replay
    sBattleUser->effectTurnsLeft = PortRule_RampageTurns(sBattleUser->effectTurnsLeft); // PORT: battle rules
}

/*
    Queue the trainer-battle failure response for Teleport, Roar and Whirlwind.
    Teleport has a separate presentation kind and message from the other two.
*/
void BattleEffect_WildBattleOnlyMoves(void) {
    if (PortRule_SwitchingMove()) { return; } // PORT: battle rules
    if (sBattleUser->moveCache.moveId == TELEPORT) {
        sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_TELEPORT;
        BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x53);
        return;
    }
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_FAILED;
    BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
    // But, it failed!
    BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x52, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
}

/* Initialize total/remaining hits; Twineedle then uses the secondary poison effect. */
void BattleEffect_MultiHit(void) {
    s32 rng;

    if (!(sBattleUser->immobilizedReason & IMMOBILIZED_MULTI_HIT)) {
        sBattleUser->immobilizedReason |= IMMOBILIZED_MULTI_HIT;

        switch (sBattleUser->moveCache.effect) {
            case EFFECT_TWINEEDLE:
                sBattleUser->moveCache.effect = EFFECT_POISON_20_PERCENT;

            case EFFECT_ATTACK_TWICE:
                sBattleUser->effectCounter = 2;
                sBattleUser->effectTurnsLeft = sBattleUser->effectCounter;
                break;

            default:
                rng = PortRule_StrikeCount(); // PORT: battle rules
                if (rng != 0) {
                    sBattleUser->effectTurnsLeft = sBattleUser->effectCounter = rng;
                    break;
                }
                rng = PortReplay_Roll(PORT_REPLAY_ROLL_HITS, Battle_Random()) & 3; // PORT: Showdown replay
                if (rng >= 2) {
                    rng = PortReplay_Roll(PORT_REPLAY_ROLL_HITS, Battle_Random()) & 3; // PORT: Showdown replay
                }
                sBattleUser->effectTurnsLeft = sBattleUser->effectCounter = rng + 2;
                break;
        }

        sMultihitCount = sBattleUser->effectCounter - 1;
        sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_MULTI_HIT;
    }
}

/* Roll flinching unless Substitute blocks it; non-Stadium rules also clear recharge. */
void BattleEffect_Flinch(void) {
    if (!(sBattleTarget->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE)) {
        if (!PortRule_FlinchMovesCancelRecharge()) { // PORT: battle rules
            if (sBattleUser->moveCache.effect == EFFECT_FLINCH_10_PERCENT) {
                if (!PortRule_ChanceComesUp(PortReplay_Roll(PORT_REPLAY_ROLL_SIDE_EFFECT, Battle_Random()), PortRule_SideEffectPercent(sBattleUser, 10))) { // PORT: battle rules, replay
                    return;
                }
            } else if (!PortRule_ChanceComesUp(PortReplay_Roll(PORT_REPLAY_ROLL_SIDE_EFFECT, Battle_Random()), PortRule_SideEffectPercent(sBattleUser, 30))) { // PORT: battle rules, replay
                return;
            }
        } else {
            sBattleTarget->volatileStatusFlags &= ~VOLATILE_STATUS_RECHARGE;
            if (sBattleUser->moveCache.effect == EFFECT_FLINCH_10_PERCENT) {
                if (!PortRule_ChanceComesUp(PortReplay_Roll(PORT_REPLAY_ROLL_SIDE_EFFECT, Battle_Random()), PortRule_SideEffectPercent(sBattleUser, 10))) { // PORT: battle rules, replay
                    return;
                }
            } else if (!PortRule_ChanceComesUp(PortReplay_Roll(PORT_REPLAY_ROLL_SIDE_EFFECT, Battle_Random()), PortRule_SideEffectPercent(sBattleUser, 30))) { // PORT: battle rules, replay
                return;
            }
        }
        if (!PortRule_CannotBeMadeToFlinch(sBattleTarget)) { // PORT: battle rules
            sBattleTarget->immobilizedReason |= IMMOBILIZED_FLINCHED;
        }
        if (PortRule_FlinchCancelsRecharge()) { // PORT: battle rules
            sBattleTarget->volatileStatusFlags &= ~VOLATILE_STATUS_RECHARGE;
        }
    }
}

/* Reject a slower OHKO user, otherwise set the damage sentinel and OHKO result. */
void BattleEffect_OHKO(void) {
    sBattleDamage = 0;
    sBattleCritFlag = 0xFF;
    if (PortRule_OhkoFails(sBattleUser, sBattleTarget) && (PortReplay_HitCheck() != 0)) { // PORT: battle rules, replay
        sBattleMoveFailed = 1;
        return;
    }
    sBattleDamage = 0xFFFF;
    sBattleCritFlag = 2;
}

/* Start a charge turn, mark Fly/Dig semi-invulnerability and queue the move's message. */
void BattleEffect_TwoTurnMove(void) {
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_CHARGE;
    sBattleUser->immobilizedReason |= IMMOBILIZED_CHARGING;

    if ((sBattleUser->moveCache.effect == EFFECT_FLY) || (sBattleUser->moveCache.moveId == DIG)) {
        sBattleUser->immobilizedReason |= IMMOBILIZED_SEMI_INVULNERABLE;
        if (sBattleUser->moveCache.moveId == DIG) {
            sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_DIG_START;
        }

        if (sBattleUser->moveCache.effect == EFFECT_FLY) {
            sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_FLY_START;
        }
    }

    BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));

    PortRule_ChargeTurn(sBattleUser); // PORT: battle rules

    switch (sBattleUser->moveCache.moveId) {
        case RAZOR_WIND:
            BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[2], -0x51, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
            break;

        case SOLARBEAM:
            BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[2], -0x50, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
            break;

        case SKULL_BASH:
            BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[2], -0x4F, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
            break;

        case SKY_ATTACK:
            BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[2], -0x4E, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
            break;

        case FLY:
            BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[4], -0x4D, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
            break;

        case DIG:
            BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[4], -0x4C, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
            break;
    }
}

/* Start a trapping continuation, clearing target recharge and checking Normal/Ghost immunity. */
void BattleEffect_Trap(void) {
    s32 rng;

    if (PortRule_FireSpinThaws(sBattleTarget) && (sBattleUser->moveCache.type == FIRE)) { // PORT: battle rules
        BattleEffect_SecondaryStatusChance();
    }

    if (!(sBattleUser->immobilizedReason & IMMOBILIZED_TRAPPING) && !PortRule_SubstituteStopsTrapping(sBattleTarget) && // PORT: battle rules
        (!PortRule_TrappingNeedsVulnerableTarget() || (sBattleUser->moveCache.type != NORMAL) || // PORT: battle rules
         ((sBattleTarget->types[0] != GHOST) && (sBattleTarget->types[1] != GHOST)))) {
        if (PortRule_TrappingHitCancelsRecharge()) { // PORT: battle rules
            sBattleTarget->volatileStatusFlags &= (0xFFFF & ~VOLATILE_STATUS_RECHARGE);
        }
        if (PortRule_TrapStarts(sBattleUser, sBattleTarget)) { // PORT: battle rules
            return;
        }
        sBattleUser->immobilizedReason |= IMMOBILIZED_TRAPPING;
        rng = PortReplay_Roll(PORT_REPLAY_ROLL_LONG, Battle_Random()) & 3; // PORT: Showdown replay
        if (rng >= 2) {
            rng = PortReplay_Roll(PORT_REPLAY_ROLL_LONG, Battle_Random()) & 3; // PORT: Showdown replay
        }
        sBattleUser->effectTurnsLeft = rng + 1;
    }
}

/* Set Mist on the user, or queue failure when it is already active. */
void BattleEffect_Mist(void) {
    if (sBattleUser->volatileStatusFlags & VOLATILE_STATUS_MIST) {
        sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_SELF_TARGET;
        // But, it failed!
        BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x4B);
        return;
    }
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_SELF_TARGET;
    sBattleUser->volatileStatusFlags |= VOLATILE_STATUS_MIST;
    PortRule_MistSet(); // PORT: battle rules
    BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
    BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x4A, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
}

/* Set Focus Energy on the user, or queue failure when it is already active. */
void BattleEffect_FocusEnergy(void) {
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_SELF_TARGET;
    if (sBattleUser->volatileStatusFlags & VOLATILE_STATUS_FOCUS_ENERGY) {
        BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x49);
        return;
    }
    sBattleUser->volatileStatusFlags |= VOLATILE_STATUS_FOCUS_ENERGY;
    BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
    BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x48, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
}

/* Stage recoil HP loss: half damage for Struggle, otherwise one quarter, at least one HP. */
void BattleEffect_Recoil(void) {
    s32 recoil_amount;

    sBattleUser->currentHp = sBattleUser->displayHp;

    recoil_amount = PortRule_RecoilDamage(sBattleUser, sBattleDamage); // PORT: battle rules
    PortRule_RecoilStaged(sBattleTarget); // PORT: battle rules

    if (sBattleUser->currentHp < recoil_amount) {
        sBattleUser->currentHp = 0;
    } else {
        sBattleUser->currentHp -= recoil_amount;
    }

    sBattleTarget->currentHp = sBattleTarget->displayHp;
    BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
    BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[15], -0x47, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_RECOIL;
}

/* Roll secondary confusion and initialize its duration unless Substitute blocks it. */
void BattleEffect_ConfuseChance(void) {
    if ((!PortRule_SubstituteStopsConfusionChance() || // PORT: battle rules
         !(sBattleTarget->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE)) &&
        PortRule_ConfusionComesUp(sBattleUser, PortReplay_Roll(PORT_REPLAY_ROLL_SIDE_EFFECT, Battle_Random())) && // PORT: battle rules, replay
        !(sBattleTarget->immobilizedReason & IMMOBILIZED_CONFUSED)) {
        sBattleScene.scene->hitReactionKind = BATTLE_HIT_REACTION_SECONDARY;
        sStatCanBeChangedFurther = 0;
        sBattleTarget->immobilizedReason |= IMMOBILIZED_CONFUSED;
        sBattleTarget->confusionTurnsLeft = (PortReplay_Roll(PORT_REPLAY_ROLL_LONG, Battle_Random()) & 3) + 2; // PORT: Showdown replay
        BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[7], -0x46, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
    }
}

/* Apply direct confusion after move-success checks, or queue its failure response. */
void BattleEffect_Confuse(void) {
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_TARGET_STATUS;
    sConfused = 0;

    if (!(sBattleTarget->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE) ||
        PortRule_SoundPassesSubstitute(sBattleUser)) { // PORT: battle rules
        HandleMoveEffectFlags();
        if ((sBattleMoveFailed == 0) && !(sBattleTarget->immobilizedReason & IMMOBILIZED_CONFUSED)) {
            sConfused = 1;
            sBattleTarget->immobilizedReason |= IMMOBILIZED_CONFUSED;
            sBattleTarget->confusionTurnsLeft = (PortReplay_Roll(PORT_REPLAY_ROLL_LONG, Battle_Random()) & 3) + 2; // PORT: Showdown replay
            BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
            BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x45, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
            return;
        }
    }

    if (D_843C4DA9 == 0) {
        // But, it failed!
        BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x44);
    }
}

/* Apply paralysis and its Speed cut, with the Electric/Ground immunity check. */
void BattleEffect_Paralyze(void) {
    if (PortRule_PowderStopped()) { return; } // PORT: battle rules

    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_TARGET_STATUS;
    if (sBattleTarget->pendingStatusCondition == 0 || PortRule_GroundBeforeStatus(sBattleUser, sBattleTarget)) { // PORT: battle rules
        if (((sBattleUser->moveCache.type != ELECTRIC) ||
             ((sBattleTarget->types[0] != GROUND) && (sBattleTarget->types[1] != GROUND))) &&
            !PortRule_GlareStopped(sBattleUser->moveCache.moveId, sBattleTarget) && // PORT: battle rules
            !PortRule_ParalysisImmune(sBattleTarget)) { // PORT: battle rules
            HandleMoveEffectFlags();
            if (sBattleMoveFailed == 0) {
                sBattleTarget->pendingStatusCondition |= STATUS_PARALYSIS;
                ApplyParalysisSpeedCut(sActivePokemon[!sBattleScene.scene->actingSide]);
                BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
                BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x43, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
                return;
            }
        } else {
            sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_FAILED;
            sConfused = 0;
            BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x42);
            return;
        }
    }

    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_FAILED;
    sConfused = 0;
    BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
    BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x41, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
}

/* Spend one quarter of maximum HP to create a Substitute when enough HP remains. */
void BattleEffect_Substitute(void) {
    s32 substitute_health;

    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_NO_ACTION;
    if (sBattleUser->volatileStatusFlags & VOLATILE_STATUS_SUBSTITUTE) {
        BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
        BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], BATTLE_MSG_SUBSTITUTE_EXISTS, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
        return;
    }

    substitute_health = sBattleUser->maxHp >> 2;
    if (PortRule_SubstituteCostsTooMuch(substitute_health, sBattleUser->displayHp)) { // PORT: battle rules
        BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], BATTLE_MSG_SUBSTITUTE_LOW_HP);
        return;
    }

    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_SUBSTITUTE;
    sBattleUser->substituteHp = substitute_health;
    sBattleUser->displayHp -= substitute_health;
    sBattleUser->volatileStatusFlags |= VOLATILE_STATUS_SUBSTITUTE;
    PortRule_SubstituteMade(sBattleUser); // PORT: battle rules
    BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
    BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], BATTLE_MSG_SUBSTITUTE_CREATED, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
}

/* Mark the user as needing a recharge turn; Battle_CheckMonCanAct consumes the flag. */
void BattleEffect_Recharge(void) {
    sBattleUser->volatileStatusFlags |= VOLATILE_STATUS_RECHARGE;
}

/* Enable Rage's move lock and subsequent Attack boosts. */
void BattleEffect_Rage(void) {
    sBattleUser->volatileStatusFlags |= VOLATILE_STATUS_RAGE;
}

/* Replace the selected move slot with a randomly chosen nonempty target move. */
void BattleEffect_Mimic(void) {
    ActivePokemonState* sp24 = &sActivePokemon[sBattleScene.scene->actingSide]->state;
    s32 var_t0;
    u8 temp_v0;
    s32 port_move; // PORT: battle rules

    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_SELF_TARGET;
    HandleMoveEffectFlags();

    if ((sBattleMoveFailed == 0) && !(sBattleTarget->immobilizedReason & IMMOBILIZED_SEMI_INVULNERABLE)) {
        D_843C4DAA = 1;
        port_move = PortRule_MimicMove(sBattleUser, sBattleTarget); // PORT: battle rules
        if (port_move < 0) {                                        // PORT: battle rules
            do {
                var_t0 = BattleAnim_RandomRange(4);
                if (var_t0 >= 4) {
                    var_t0 = 3;
                }
                temp_v0 = sBattleTarget->moves[var_t0];
            } while (temp_v0 == 0);
            port_move = temp_v0; // PORT: battle rules
        }
        if ((port_move != 0) && !PortRule_MimicRefuses(sBattleUser, port_move)) { // PORT: battle rules
            temp_v0 = PortReplay_GotMove(port_move); // PORT: Showdown replay (src/port/enhancements/showdown_battle.c)

            sBattleUser->moves[sp24->selectedMoveIndex] = temp_v0;
            PortRule_Mimicked(sBattleUser, sp24->selectedMoveIndex, temp_v0); // PORT: battle rules
            BATTLE_SET_MESSAGE_TOKEN(0x1E, Text_GetString(NULL, 0, sMoveNameTable, port_move - 1));
            BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x40, gMoveDisplayInfo[port_move - 1].unk_04);
            return;
        }
    }

    BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x3F);
}

/* Seed a non-Grass target after move-success checks unless already seeded. */
void BattleEffect_LeechSeed(void) {
    HandleMoveEffectFlags();

    if ((sBattleMoveFailed == 0) && (sBattleTarget->types[0] != GRASS) && (sBattleTarget->types[1] != GRASS)) {
        if (!(sBattleTarget->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED)) {
            sBattleTarget->volatileStatusFlags |= VOLATILE_STATUS_LEECH_SEED;
            BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
            BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x3E, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
            return;
        }
    }

    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_FAILED;
    if (PortRule_SeedShowsImmunity(sBattleTarget)) { // PORT: battle rules
        BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x42);
        return;
    }
    BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
    BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x3D, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
    PortRule_LeechSeedFailureText(); // PORT: battle rules
}

/* Select the self-target presentation and queue Splash's no-effect message. */
void BattleEffect_Splash(void) {
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_SELF_TARGET;
    BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x3C);
}

/* Disable a random nonempty target move, packing its slot and duration into one byte. */
void BattleEffect_Disable(void) {
    s32 move_slot_to_disable;
    s32 disable_duration;
    s32 port_slot; // PORT: battle rules

    HandleMoveEffectFlags();

    if (sBattleMoveFailed == 0) {
        sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_DISABLE;
        if ((sBattleTarget->disabledMoveState == 0) && !PortRule_DisableFindsNoPp(sBattleTarget)) { // PORT: battle rules
            port_slot = PortRule_DisabledMoveSlot(sBattleTarget); // PORT: battle rules
            move_slot_to_disable = port_slot;                     // PORT: battle rules
            if (port_slot == -1) {                                // PORT: battle rules
                do {
                    move_slot_to_disable = PortReplay_DisabledSlot(sBattleTarget->moves, Battle_Random() & 3); // PORT: Showdown replay
                } while ((sBattleTarget->moves[move_slot_to_disable] == 0) ||
                         PortRule_DisableSkips(sBattleTarget, move_slot_to_disable)); // PORT: battle rules
            }
            if ((port_slot != -2) && !PortRule_DisableRefusesEmpty(sBattleTarget, move_slot_to_disable)) { // PORT: battle rules
                disable_duration = PortRule_DisableCount(Battle_Random()); // PORT: battle rules
                sBattleTarget->disabledMoveState = (move_slot_to_disable * 0x10) + disable_duration;
                sBattleTarget->disabledMove = sBattleTarget->moves[move_slot_to_disable];
                BATTLE_SET_MESSAGE_TOKEN(0x1E, Text_GetString(NULL, 0, sMoveNameTable, sBattleTarget->disabledMove - 1));
                BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x3B, gMoveDisplayInfo[sBattleTarget->disabledMove - 1].unk_04);
                return;
            }
        }
    }

    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_FAILED;
    BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x3A);
}

/* Queue Pay Day's effect message; this handler does not update a money total. */
void BattleEffect_PayDay(void) {
    BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x39);
}

/* Copy both target types to the user unless the target is semi-invulnerable. */
void BattleEffect_Conversion(void) {
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_SELF_TARGET;
    if (PortRule_Converted(sBattleUser)) { return; } // PORT: battle rules
    if (!(sBattleTarget->immobilizedReason & IMMOBILIZED_SEMI_INVULNERABLE)) {
        sBattleUser->types[0] = sBattleTarget->types[0];
        sBattleUser->types[1] = sBattleTarget->types[1];
        BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x38, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
    } else {
        BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x37);
    }
}

/* Reset stages/stats on both sides and clear the rule-dependent status/effect subsets. */
void BattleEffect_Haze(void) {
    s32 i;
    BattleMonRuntime* pokemon_runtime1 = &sActivePokemon[0]->state.runtime;
    BattleMonRuntime* pokemon_runtime2 = &sActivePokemon[1]->state.runtime;

    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_HAZE;

    for (i = 0; i < 8; i++) {
        pokemon_runtime1->statChanges[i] = 7;
        pokemon_runtime2->statChanges[i] = 7;
    }

    pokemon_runtime1->modifiedAttack = pokemon_runtime1->unmodifiedAttack;
    pokemon_runtime1->modifiedDefense = pokemon_runtime1->unmodifiedDefense;
    pokemon_runtime1->modifiedSpeed = pokemon_runtime1->unmodifiedSpeed;
    pokemon_runtime1->modifiedSpecial = pokemon_runtime1->unmodifiedSpecial;
    pokemon_runtime2->modifiedAttack = pokemon_runtime2->unmodifiedAttack;
    pokemon_runtime2->modifiedDefense = pokemon_runtime2->unmodifiedDefense;
    pokemon_runtime2->modifiedSpeed = pokemon_runtime2->unmodifiedSpeed;
    pokemon_runtime2->modifiedSpecial = pokemon_runtime2->unmodifiedSpecial;

    if (PortRule_HazeCuresTarget() && // PORT: battle rules
        (sBattleTarget->pendingStatusCondition & (STATUS_FREEZE | STATUS_SLEEP_MASK)) &&
        (!(sBattleTarget->immobilizedReason & IMMOBILIZED_CHARGING) || PortRule_HazeStopsCharging()) && // PORT: battle rules
        !PortRule_HazeThawedActs(sBattleTarget)) { // PORT: battle rules
        sBattleTarget->usedMove = PortRule_HazeLostTurn(sBattleTarget, 0xFE); // PORT: battle rules
    }

    // clang-format off
    if (PortRule_HazeCuresTarget()) { sBattleTarget->pendingStatusCondition = 0; } // PORT: battle rules
    if (PortRule_HazeCuresUser()) { sBattleUser->pendingStatusCondition = 0; } // PORT: battle rules
    // clang-format on

    if (PortRule_HazeRemovesDisable()) { // PORT: battle rules
        pokemon_runtime1->disabledMoveState = pokemon_runtime2->disabledMoveState = 0;
        pokemon_runtime1->disabledMove = pokemon_runtime2->disabledMove = 0;
    }
    pokemon_runtime1->immobilizedReason &= ~PortRule_HazeConfusionBit(); // PORT: battle rules
    pokemon_runtime1->volatileStatusFlags &= PortRule_HazeKeepsVolatile( // PORT: battle rules
        0x08 | VOLATILE_STATUS_RECHARGE | VOLATILE_STATUS_SUBSTITUTE | VOLATILE_STATUS_RAGE);
    pokemon_runtime1->uniqueStatusFlags &= PortRule_HazeKeepsUnique(pokemon_runtime1, UNIQUE_STATUS_TRANSFORM); // PORT: battle rules
    pokemon_runtime2->immobilizedReason &= ~PortRule_HazeConfusionBit(); // PORT: battle rules
    pokemon_runtime2->volatileStatusFlags &= PortRule_HazeKeepsVolatile( // PORT: battle rules
        0x08 | VOLATILE_STATUS_RECHARGE | VOLATILE_STATUS_SUBSTITUTE | VOLATILE_STATUS_RAGE);
    pokemon_runtime2->uniqueStatusFlags &= PortRule_HazeKeepsUnique(pokemon_runtime2, UNIQUE_STATUS_TRANSFORM); // PORT: battle rules
    PortRule_HazeDone(); // PORT: battle rules
    sBattleUser->scaleResize = 0;
    sBattleTarget->scaleResize = 0;

    BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x36);
}

/* Heal half maximum HP, or apply Rest's sleep and full heal, capped at maximum HP. */
void BattleEffect_Heal(void) {
    u8 pending_status_condition;
    ActivePokemonState* state;
    BattleMonRuntime* runtime;

    state = &sActivePokemon[sBattleScene.scene->actingSide]->state;
    runtime = &sActivePokemon[sBattleScene.scene->actingSide]->state.runtime;

    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_HEAL;
    if ((sBattleUser->displayHp != sBattleUser->maxHp) &&
        !PortRule_TakesHpForFull(sBattleUser->displayHp, sBattleUser->maxHp)) { // PORT: battle rules
        if (sBattleUser->moveCache.moveId == REST) {
            pending_status_condition = sBattleUser->pendingStatusCondition;

            sBattleUser->pendingStatusCondition = PortRule_RestTurns(sBattleUser, state->rosterIndex + state->teamMemberIndex * 3); // PORT: battle rules
            runtime->roster[state->rosterIndex + state->teamMemberIndex * 3] = sBattleUser->pendingStatusCondition; // PORT: battle rules

            if (pending_status_condition != 0) {
                if (PortRule_RestEndsBadPoison()) { // PORT: battle rules
                    sBattleUser->uniqueStatusFlags &= ~UNIQUE_STATUS_TOXIC;
                }
                if (PortRule_RestUndoesStatCuts()) { // PORT: battle rules
                    BattleEffect_ApplyStatStageMultiplier(&sBattleUser->modifiedAttack, sBattleUser->unmodifiedAttack,
                                                          sBattleUser->statChanges[0]);
                    BattleEffect_ApplyStatStageMultiplier(&sBattleUser->modifiedSpeed, sBattleUser->unmodifiedSpeed,
                                                          sBattleUser->statChanges[2]);
                }
                BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
                BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x35, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
            } else {
                BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
                BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x34, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
            }
            sBattleUser->displayHp += sBattleUser->maxHp;
        } else {
            sBattleUser->displayHp += PortRule_RecoverAmount(sBattleUser, sBattleUser->maxHp / 2); // PORT: battle rules
        }

        if (sBattleUser->maxHp < sBattleUser->displayHp) {
            sBattleUser->displayHp = sBattleUser->maxHp;
        }

        BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
        BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[4], -0x33, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
        return;
    }

    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_NO_ACTION;
    sBattleMoveFailed = 1;
    BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x32);
}

/* Copy the target's battle form, moves, stats and stages while preserving the user's HP. */
void BattleEffect_Transform(void) {
    s32 i;
    ActivePokemonState* pokemon1_state;
    ActivePokemonState* pokemon2_state;
#if !defined(VERSION_JP)
    BattleMonRuntime* user;
#endif

    pokemon1_state = &sActivePokemon[sBattleScene.scene->actingSide]->state;
    pokemon2_state = &sActivePokemon[!sBattleScene.scene->actingSide]->state;

    if (PortRule_TransformBlocksDitto() && // PORT: battle rules
        ((((sBattleTarget->uniqueStatusFlags & 8) == 0) && (sBattleTarget->id == 0x84)) ||
         (((sBattleTarget->uniqueStatusFlags & 8) != 0) && (pokemon2_state->transformedIntoSpecies == 0x84)))) {
        sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_NO_ACTION;
        BATTLE_SET_MESSAGE_TOKEN(0x1B, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        BATTLE_QUEUE_MESSAGE2(sBattleMessageQueues->buffer[1], BATTLE_MSG_TRANSFORM_DITTO_BLOCKED,
                              Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]),
                              Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        return;
    }

#if defined(VERSION_JP)
    // FAKE: JP reads sBattleUser directly; the dead check keeps it loaded first.
    if (sBattleUser) {}
    if (!PortRule_TransformCannotCopy(sBattleUser, sBattleTarget) && // PORT: battle rules
#else
    user = sBattleUser;
    if (!PortRule_TransformCannotCopy(user, sBattleTarget) && // PORT: battle rules
#endif
        !PortRule_TransformRefusesTransformed(sBattleUser, sBattleTarget) && // PORT: battle rules
        (!PortRule_TransformBlocksDitto() || (sBattleTarget->moves[0] != TRANSFORM) || // PORT: battle rules
         (sBattleTarget->moves[1] != 0))) {
        sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_TRANSFORM;
        BATTLE_SET_MESSAGE_TOKEN(0x1B, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[4], -0x31, Battle_GetActiveMonNickname(sActivePokemon[!sBattleScene.scene->actingSide]));
        sBattleUser->uniqueStatusFlags |= UNIQUE_STATUS_TRANSFORM;

        if (sBattleTarget->uniqueStatusFlags & UNIQUE_STATUS_TRANSFORM) {
            pokemon1_state->transformedIntoSpecies = pokemon2_state->transformedIntoSpecies;
        } else {
            pokemon1_state->transformedIntoSpecies = sBattleTarget->id;
        }

        sBattleUser->types[0] = sBattleTarget->types[0];
        sBattleUser->types[1] = sBattleTarget->types[1];
        sBattleUser->moves[0] = sBattleTarget->moves[0];
        sBattleUser->moves[1] = sBattleTarget->moves[1];
        sBattleUser->moves[2] = sBattleTarget->moves[2];
        sBattleUser->moves[3] = sBattleTarget->moves[3];
        if (PortRule_TransformCopiesDvs()) { sBattleUser->unk_24 = sBattleTarget->unk_24; } // PORT: battle rules
        sBattleUser->modifiedAttack = sBattleTarget->modifiedAttack;
        sBattleUser->modifiedDefense = sBattleTarget->modifiedDefense;
        sBattleUser->modifiedSpeed = sBattleTarget->modifiedSpeed;
        sBattleUser->modifiedSpecial = sBattleTarget->modifiedSpecial;

        for (i = 0; i < 4; i++) {
            if (sBattleTarget->moves[i] == 0) {
                break;
            }
            sBattleUser->pp[i] = 5;
        }

        sBattleUser->unmodifiedAttack = sBattleTarget->unmodifiedAttack;
        sBattleUser->unmodifiedDefense = sBattleTarget->unmodifiedDefense;
        sBattleUser->unmodifiedSpeed = sBattleTarget->unmodifiedSpeed;
        sBattleUser->unmodifiedSpecial = sBattleTarget->unmodifiedSpecial;

        for (i = 0; i < 8; i++) {
            sBattleUser->statChanges[i] = sBattleTarget->statChanges[i];
        }
        PortRule_TransformCopied(sBattleUser, sBattleTarget); // PORT: battle rules
        // PORT: Harder vs Mewtwo: transformed into its Mewtwo, the user gets its vanilla moveset (enhancements)
        PortRule_Transformed(sActivePokemon[sBattleScene.scene->actingSide]); // PORT: battle rules
        PortRule_TransformCopiesMinimize(sBattleUser); // PORT: battle rules
        PortRule_SpDefCopied(sActivePokemon[sBattleScene.scene->actingSide], sActivePokemon[!sBattleScene.scene->actingSide]); // PORT: battle rules
        PortEnh_MewtwoTransformed(sBattleUser, sActivePokemon[!sBattleScene.scene->actingSide]);
        return;
    }

    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_NO_ACTION;
    BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], BATTLE_MSG_TRANSFORM_FAILED);
}

/* Set the appropriate independent screen bit, or queue the already-active response. */
void BattleEffect_ReflectLightScreen(void) {
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_SELF_TARGET;
    if (sBattleUser->moveCache.effect == EFFECT_LIGHT_SCREEN) {
        if (!(sBattleUser->uniqueStatusFlags & UNIQUE_STATUS_LIGHT_SCREEN)) {
            sBattleUser->uniqueStatusFlags |= UNIQUE_STATUS_LIGHT_SCREEN;
            PortRule_ScreenRaised(sBattleUser, UNIQUE_STATUS_LIGHT_SCREEN); // PORT: battle rules
            BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
            BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], BATTLE_MSG_LIGHT_SCREEN_SET, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
        } else {
            BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], BATTLE_MSG_LIGHT_SCREEN_FAILED);
        }
    } else if (!(sBattleUser->uniqueStatusFlags & UNIQUE_STATUS_REFLECT)) {
        sBattleUser->uniqueStatusFlags |= UNIQUE_STATUS_REFLECT;
        PortRule_ScreenRaised(sBattleUser, UNIQUE_STATUS_REFLECT); // PORT: battle rules
        BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
        BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], BATTLE_MSG_REFLECT_SET, Battle_GetActiveMonNickname(sActivePokemon[sBattleScene.scene->actingSide]));
    } else {
        BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], BATTLE_MSG_REFLECT_FAILED);
    }
}

/* Dispatch the cached effect through its 1-based handler slot; NULL slots do nothing. */
void BattleEffect_RunMoveEffect(void) {
    BattleMonRuntime* runtime = &sActivePokemon[sBattleScene.scene->actingSide]->state.runtime;
    s32 idx = runtime->moveCache.effect;

    if (sMoveEffectHandlers[idx - 1] != NULL) {
        sMoveEffectHandlers[idx - 1]();
    }
}

/* Entry point used by the turn engine to invoke the cached move-effect handler. */
void BattleEffect_ExecuteMoveEffect(void) {
    BattleEffect_RunMoveEffect();
}
