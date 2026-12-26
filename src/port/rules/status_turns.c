// Sleep, freeze, paralysis, poison, confusion and flinching.
#include "rule_answers.h"
#include "src/text_system.h"

#define MSG_ICE_MELTED (-0x77)
#define MSG_BECAME_CONFUSED (-0x45)
#define SLEEP_COUNTER_MAX 7 // the status byte has three bits for it
#define NO_ACTION 0xFF

static u32 sTurn;           // turns begun in this battle
static u32 sFrozenTurn[2];  // the turn in which a side's Pokémon froze
static u8 sLongSleep[2];    // one bit per party member: asleep one turn longer than the counter can say
static u8 sThawedSide;      // side + 1 that thawed as the turn began, until its message is queued

void Rules_StatusBattleBegin(void) {
    sTurn = 0;
    sFrozenTurn[0] = sFrozenTurn[1] = 0;
    sLongSleep[0] = sLongSleep[1] = 0;
    sThawedSide = 0;
}

static s32 MemberBit(s32 side) {
    ActivePokemonState* state = &sActivePokemon[side]->state;

    return 1 << (state->rosterIndex + state->teamMemberIndex * 3);
}

// Sleep

// how many turns are lost, from a random byte; 0: roll again
s32 PortRule_SleepRoll(s32 roll) {
    s32 turns;

    if (RULE_IS(SLP_DURATION, 1_TO_3_TURNS_BUT_1)) {
        turns = roll & 7;
        if (turns == 1) {
            turns = Battle_Random() & 7;
        }
        return (turns <= 3) ? turns : 0;
    }
    if (RULE_IS(SLP_DURATION, ONE_TO_FOUR)) {
        return (roll & 3) + 1;
    }
    return roll & (RULE_IS(SLP_DURATION, ONE_TO_SEVEN) ? 7 : 3);
}

// whether the chosen move is used on the turn the counter reaches 0
s32 Rules_WakerMoves(void) {
    return RULE_IS(SLP_ACT_ON_WAKE, THE_POKEMON_WAKES_UP_AND_MOVES);
}

// The counter for this many lost turns. A Pokémon that moves as it wakes counts one more.
s32 PortRule_SleepCounter(BattleMonRuntime* target, s32 lost) {
    s32 side = SideOf(target);
    s32 counter = lost + Rules_WakerMoves();

    sLongSleep[side] &= ~MemberBit(side);
    if (counter > SLEEP_COUNTER_MAX) {
        counter = SLEEP_COUNTER_MAX;
        sLongSleep[side] |= MemberBit(side);
    }
    return counter;
}

// Before a sleeper's counter goes down
void PortRule_SleepLasts(BattleMonRuntime* sleeper) {
    s32 side = SideOf(sleeper);

    if ((sleeper->pendingStatusCondition & STATUS_SLEEP_MASK) == 1 && (sLongSleep[side] & MemberBit(side))) {
        sLongSleep[side] &= ~MemberBit(side);
        sleeper->pendingStatusCondition++;
    }
}

// whether the player's move is ignored, because the Pokémon can't be told anything
s32 PortRule_StatusChoosesMove(BattleMonRuntime* mon) {
    if (RULE_IS(SLP_SLEEP_TALK_LIKE_LOCKS, A_MOVE_IS_CHOSEN_NORMALLY_EVERY)) {
        return TRUE;
    }
    return (mon->pendingStatusCondition & STATUS_FREEZE) &&
           RULE_IS(FRZ_DEFROST_USES_STALE_MOVE, THE_MOVE_THE_PLAYER_CHOSE_THIS);
}

s32 PortRule_StatusKeepsStoredMove(BattleMonRuntime* mon) {
    return (mon->pendingStatusCondition & (STATUS_FREEZE | STATUS_SLEEP_MASK)) && !PortRule_StatusChoosesMove(mon);
}

// no move list at all, so the highlighted slot stays too
s32 PortRule_FightOffersNoMoves(void) {
    return RULE_IS(SLP_SLEEP_TALK_LIKE_LOCKS, BATTLE_MENU_BUT_FIGHT_OFFERS);
}

s32 PortRule_StatusKeepsSlot(BattleMonRuntime* mon) {
    return PortRule_FightOffersNoMoves() && PortRule_StatusKeepsStoredMove(mon);
}

// A Pokémon that wakes or thaws moves at once. Its stored move may be none at all.
void PortRule_MoveOnWaking(ActivePokemonState* state) {
    BattleMonRuntime* mon = &state->runtime;

    if (mon->usedMove == 0 || mon->usedMove > STRUGGLE) {
        mon->usedMove = mon->moves[state->selectedMoveIndex & 3];
        if (mon->usedMove == 0) {
            mon->usedMove = mon->moves[0];
        }
    }
}

s32 PortRule_SleepKeepsRecharge(void) {
    return RULE_IS(SLP_RECHARGE_CLEARED_BY_SLEEP, THE_RECHARGE_IS_STILL_OWED) ||
           RULE_IS(SLP_RECHARGE_CLEARED_BY_SLEEP, THE_RECHARGE_RUNS_OUT_ASLEEP);
}

s32 PortRule_SleepAlwaysHitsRecharging(void) {
    return !RULE_IS(SLP_ON_RECHARGING, NO_SPECIAL_CASE);
}

s32 PortRule_SleepRollsHitFirst(void) {
    return RULE_IS(SLP_STATUS_VS_MISS_MESSAGE, IMMUNITY_THEN_A_MISS_THEN);
}

// A recharge that sleep or freeze left in place is paid before either counts
s32 PortRule_RechargeComesFirst(BattleMonRuntime* mon) {
    if (!(mon->volatileStatusFlags & VOLATILE_STATUS_RECHARGE)) {
        return FALSE;
    }
    if (mon->pendingStatusCondition & STATUS_SLEEP_MASK) {
        return RULE_IS(SLP_RECHARGE_CLEARED_BY_SLEEP, THE_RECHARGE_IS_STILL_OWED);
    }
    return !PortRule_RechargeChecksBeforeFlinch() &&
           RULE_IS(FRZ_PLAYER_ENEMY_RECHARGE_ASYMMETRY, KEPT_FOR_BOTH_SIDES_BUT_SIMPLY);
}

// Freeze

void Rules_Frozen(BattleMonRuntime* mon) {
    sFrozenTurn[SideOf(mon)] = sTurn;
}

// before a frozen Pokémon's move
s32 PortRule_ThawsBeforeMoving(void) {
    return RULE_IS(FRZ_THAW_CHANCE, 20_BEFORE_EACH_MOVE_ATTEMPT) && Rules_PlainChanceComesUp(Battle_Random(), 20);
}

// The orders of a turn are in: the last turn has ended, so its thawing is due
void PortRule_OrdersAreIn(void) {
    s32 side;

    for (side = 0; side < 2; side++) {
        ActivePokemon* active = sActivePokemon[side];
        BattleMonRuntime* mon = &active->state.runtime;

        if (!(mon->pendingStatusCondition & STATUS_SLEEP_MASK)) {
            sLongSleep[side] &= ~MemberBit(side); // cured: a later Rest counts for itself
        }
        if (RULE_IS(FRZ_THAW_CHANCE, 25_256_9_8_AT_THE_END) && (mon->pendingStatusCondition & STATUS_FREEZE) &&
            sFrozenTurn[side] != sTurn && Battle_Random() < 25) {
            mon->pendingStatusCondition = 0;
            active->teamRoster->pokemonPicked[active->state.rosterIndex].statusCondition = 0;
            sThawedSide = side + 1;
        }
        if (RULE_IS(FLN_WHEN_TARGET_MOVED_FIRST, A_FLINCH_NEVER_CARRIES_OVER)) {
            mon->immobilizedReason &= ~IMMOBILIZED_FLINCHED;
        }
    }
    sTurn++;
}

// the text of an action has been cleared
void Rules_SayThawed(void) {
    if (sThawedSide != 0) {
        BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[sThawedSide - 1]));
        BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[13], MSG_ICE_MELTED,
                              Battle_GetActiveMonNickname(sActivePokemon[sThawedSide - 1]));
        sThawedSide = 0;
    }
}

s32 PortRule_FireSpinThaws(BattleMonRuntime* target) {
    return RULE_IS(FRZ_FIRE_SPIN_THAW, FIRE_SPIN_THAWS_LIKE_ANY_DAMAGING) && (target->pendingStatusCondition & STATUS_FREEZE);
}

// a Pokémon that Haze thaws may still act, with whatever move it has stored
s32 PortRule_HazeThawedActs(BattleMonRuntime* target) {
    if (!RULE_IS(FRZ_HAZE_THAW, THAWS_THE_FOE_WHICH_CAN_STILL) || !(target->pendingStatusCondition & STATUS_FREEZE)) {
        return FALSE;
    }
    if (target->usedMove == 0) {
        target->usedMove = NO_ACTION;
    }
    return TRUE;
}

// Paralysis

s32 PortRule_ParalysisImmune(BattleMonRuntime* target) {
    return RULE_IS(PAR_ELECTRIC_IMMUNE, FULLY_IMMUNE_TO_PARALYSIS) &&
           (target->types[0] == ELECTRIC || target->types[1] == ELECTRIC);
}

s32 PortRule_ParalysisSpeedShift(void) {
    return RULE_IS(PAR_SPEED_CUT, SPEED_2) ? 1 : 2;
}

// Full paralysis has cancelled what mon was doing
void PortRule_AfterFullParalysis(BattleMonRuntime* mon) {
    s32 ends = 0xFF & ~(IMMOBILIZED_MULTI_HIT | IMMOBILIZED_FLINCHED | IMMOBILIZED_CONFUSED);

    if (RULE_IS(PAR_FULL_PARA_INTERRUPTS, BIDE_THRASH_CHARGING_TRAPPING_FLY)) {
        ends &= ~IMMOBILIZED_SEMI_INVULNERABLE; // out of reach until it completes a two-turn move or hurts itself
    } else if (RULE_IS(PAR_FULL_PARA_INTERRUPTS, BIDE_THRASH_AND_CHARGING_THE_FOE)) {
        ends &= ~IMMOBILIZED_TRAPPING;
    } else if (RULE_IS(PAR_FULL_PARA_INTERRUPTS, BIDE_THRASH_AND_CHARGING_THRASH_CAN)) {
        ends &= ~IMMOBILIZED_TRAPPING;
        mon->volatileStatusFlags &= ~VOLATILE_STATUS_RAGE;
        // the lost turn was the rampage's last
        if ((mon->immobilizedReason & IMMOBILIZED_THRASHING) && mon->effectTurnsLeft <= 1 &&
            !(mon->immobilizedReason & IMMOBILIZED_CONFUSED)) {
            s32 side = SideOf(mon);

            mon->immobilizedReason |= IMMOBILIZED_CONFUSED;
            mon->confusionTurnsLeft = (Battle_Random() & 3) + 2;
            BATTLE_SET_MESSAGE_TOKEN(0x19, Battle_GetActiveMonNickname(sActivePokemon[side]));
            BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[5], MSG_BECAME_CONFUSED,
                                  Battle_GetActiveMonNickname(sActivePokemon[side]));
        }
    }
    mon->immobilizedReason &= ~ends;
}

// Poison and burn

static s32 AtLeast1(s32 damage) {
    if (damage == 0 && !RULE_IS(PSN_MIN_RESIDUAL_ZERO, CAN_BE_0)) {
        return 1;
    }
    return damage;
}

// what poison or a burn takes, before Toxic multiplies it. Bad poison counts in sixteenths
s32 PortRule_StatusDamage(BattleMonRuntime* mon) {
    s32 shift = 4;

    if (mon->pendingStatusCondition & STATUS_BURN) {
        shift = RULE_IS(BRN_DAMAGE, 1_8_OF_MAX_HP) ? 3 : 4;
    } else if (!(mon->uniqueStatusFlags & UNIQUE_STATUS_TOXIC)) {
        shift = RULE_IS(PSN_DAMAGE, 1_8_OF_MAX_HP) ? 3 : 4;
    }
    return AtLeast1(mon->maxHp >> shift);
}

// Confusion

// whether a confused Pokémon hurts itself
s32 PortRule_SelfHitComesUp(s32 roll) {
    if (RULE_IS(CNF_SELF_HIT_CHANCE, 33)) {
        return Rules_PlainChanceComesUp(0xFF - roll, 33);
    }
    return roll >= 0x80;
}

s32 PortRule_SelfHitVaries(void) {
    return RULE_IS(CNF_SELF_HIT_DAMAGE_FORMULA, POWER_40_OWN_STATS);
}

// still confused here: it passed its roll just now
s32 PortRule_ConfusedSkipsDisable(BattleMonRuntime* mon) {
    return RULE_IS(CNF_SKIPS_DISABLED_CHECK, THE_PLAYERS_POKEMON_CAN_USE) && (mon->immobilizedReason & IMMOBILIZED_CONFUSED) &&
           !IsCom(mon);
}

// Flinching

// Whether the choice of this side's move erases both flinch marks. "The player" is the side that is not the computer,
// the first one between two players.
s32 PortRule_ChoiceClearsFlinch(BattleMonRuntime* mon) {
    if (!RULE_IS(FLN_WHEN_TARGET_MOVED_FIRST, CARRIES_OVER_IF_THE_PLAYER)) {
        return TRUE;
    }
    return !IsCom(mon) && (SideOf(mon) == 0 || IsCom(&sActivePokemon[0]->state.runtime));
}

s32 PortRule_CannotBeMadeToFlinch(BattleMonRuntime* target) {
    return RULE_IS(FLN_SLEEP_FREEZE_FLAG, SLEEPING_AND_FROZEN_POKEMON_CANNOT_BE) &&
           (target->pendingStatusCondition & (STATUS_FREEZE | STATUS_SLEEP_MASK));
}

// a turn lost to sleep or freeze
void PortRule_LostAsleepOrFrozen(BattleMonRuntime* mon) {
    if ((mon->pendingStatusCondition & STATUS_FREEZE) ? PortRule_RechargeChecksBeforeFlinch()
                                                      : RULE_IS(SLP_RECHARGE_CLEARED_BY_SLEEP, THE_RECHARGE_RUNS_OUT_ASLEEP)) {
        mon->volatileStatusFlags &= ~VOLATILE_STATUS_RECHARGE;
    }
    if (RULE_IS(FLN_SLEEP_FREEZE_FLAG, IT_IS_MARKED_BUT_THE_FLINCH)) {
        mon->immobilizedReason &= ~IMMOBILIZED_FLINCHED;
    }
}
