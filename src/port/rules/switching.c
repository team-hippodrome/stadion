// Switching in a turn, what the computer may do while locked into a move, and when Struggle comes.
#include <stdio.h>

#include "flow.h"

static u8 sDelayed; // the computer's switch waits for its turn

// the computer is one side, a player the other
static s32 ComSideAlone(void) {
    s32 com0 = IsCom(RuntimeOf(0));

    return (com0 == IsCom(RuntimeOf(1))) ? -1 : !com0;
}

// BattleScene_CollectActions: TRUE when this turn's switches happen before any move. switching: a side chose a switch,
// or has to replace a fainted Pokémon
s32 PortRule_SwitchesGoFirst(s32 switching) {
    s32 com = ComSideAlone();

    sDelayed = 0;
    if (!switching) {
        return FALSE;
    }
    if (RULE_IS(ORDER_SWITCH_PRIORITY_COM_TRAINER, IN_THE_COMS_PLACE) && com >= 0 && IsLeaving(com) &&
        !IsLeaving(!com) && sActivePokemon[!com]->state.replacementState == REPLACEMENT_NONE &&
        Battle_DetermineMoveOrder(sActivePokemon[0], sActivePokemon[1]) != com) {
        sDelayed = 1;
        return FALSE;
    }
    return TRUE;
}

s32 RuleSwitch_Delayed(void) {
    return sDelayed;
}

// Battle_StartTurn
s32 PortRule_FirstToAct(s32 first) {
    return sDelayed ? !ComSideAlone() : first;
}

// BattleScene_InitializeSwitchActions: who switches first. Side 0 if it switches at all, unless both do by choice.
s32 PortRule_FirstSwitcher(void) {
    s32 state = sActivePokemon[0]->state.replacementState;

    if (IsLeaving(0) && IsLeaving(1)) {
        if (RULE_IS(ORDER_SWITCH_PRIORITY_BOTH_SWITCH, RANDOM)) {
            s32 first = Battle_Random() & 1;

            fprintf(stderr, "[rules] side %d switches first\n", first);
            return first;
        }
        if (RULE_IS(ORDER_SWITCH_PRIORITY_BOTH_SWITCH, THE_FASTER_POKEMON_FIRST)) {
            s32 speed0 = RuntimeOf(0)->modifiedSpeed;
            s32 speed1 = RuntimeOf(1)->modifiedSpeed;
            s32 first = (speed0 != speed1) ? speed1 > speed0 : Battle_Random() & 1;

            fprintf(stderr, "[rules] side %d switches first\n", first);
            return first;
        }
    }
    return state != REPLACEMENT_VOLUNTARY_SWITCH && state != REPLACEMENT_INVOLUNTARY_SWITCH;
}

// Battle_HandleFaint: a Pokémon that faints while its switch still waits does not switch
void PortRule_FaintCancelsSwitch(ActivePokemon* pokemon) {
    if (sDelayed && pokemon->state.replacementState == REPLACEMENT_VOLUNTARY_SWITCH) {
        pokemon->state.replacementState = REPLACEMENT_NONE;
        sDelayed = 0;
    }
}

// Battle_DetermineMoveOrder: the move whose priority counts
s32 PortRule_OrderMove(ActivePokemon* pokemon) {
    BattleMonRuntime* mon = &pokemon->state.runtime;

    if (!RULE_IS(ORDER_STALE_MOVE_PRIORITY, ONLY_THE_ACTION_REALLY_CHOSEN_THIS)) {
        return mon->usedMove;
    }
    if ((mon->usedMove & 0xF0) == 0xF0) {
        return 0;
    }
    if ((mon->pendingStatusCondition & (STATUS_SLEEP_MASK | STATUS_FREEZE)) &&
        !(mon->immobilizedReason & (IMMOBILIZED_ACTION_LOCKED | IMMOBILIZED_BIDING | IMMOBILIZED_TRAPPING))) {
        return mon->moves[pokemon->state.selectedMoveIndex & 3];
    }
    return mon->usedMove;
}

static s32 Priority(s32 move) {
    switch (move) {
        case QUICK_ATTACK:
            return 1;
        case BIDE:
            return RULE_IS(BIDE_PRIORITY, YES_PRIORITY_1) ? 1 : 0;
        case COUNTER:
            return RULE_IS(COUNTER_PRIORITY_ACCURACY_PRIORITY, PRIORITY_5) ? -5 : -1;
        case ROAR:
        case WHIRLWIND:
            return RULE_IS(SM_ROAR_WHIRLWIND, FORCE_A_RANDOM_SWITCH_BUT_ONLY)    ? -1
                   : RULE_IS(SM_ROAR_WHIRLWIND, FORCE_A_RANDOM_SWITCH_BUT_CAN_MISS) ? -6
                   : RULE_IS(SM_ROAR_WHIRLWIND, FORCE_A_RANDOM_SWITCH_AND_NEVER) ? -6
                                                                                 : 0;
        case TELEPORT:
            return RULE_IS(SM_TELEPORT, SWITCHES_THE_USER_OUT) ? -6 : 0;
    }
    return 0;
}

// Battle_DetermineMoveOrder: who goes first, 0 or 1. -1: as the game decides it, which knows Quick Attack and Counter
s32 PortRule_MoveOrder(s32 first_move, s32 second_move, BattleMonRuntime* first, BattleMonRuntime* second) {
    s32 a = Priority(first_move);
    s32 b = Priority(second_move);

    if (a != b) {
        return b > a;
    }
    if (a == 0 || first_move == second_move) {
        return -1;
    }
    if (first->modifiedSpeed != second->modifiedSpeed) {
        return second->modifiedSpeed > first->modifiedSpeed;
    }
    return Battle_Random() >= 0x80;
}

// Whether Speed decided that first_side goes first this turn, and not a priority, a hold or a switch that waits
s32 PortRule_SpeedDecidedOrder(s32 first_side) {
    return !sDelayed && !PortRule_HeldGoesSecond(RuntimeOf(!first_side)) &&
           Priority(PortRule_OrderMove(sActivePokemon[0])) == Priority(PortRule_OrderMove(sActivePokemon[1]));
}

// Whether the computer, locked into something, may still use a trainer's switch
s32 PortRule_ComMayLeaveLock(BattleMonRuntime* mon) {
    s32 recharging = mon->volatileStatusFlags & VOLATILE_STATUS_RECHARGE;
    s32 raging = mon->volatileStatusFlags & VOLATILE_STATUS_RAGE;
    s32 locked = mon->immobilizedReason & IMMOBILIZED_ACTION_LOCKED;

    if (!recharging && !raging && !locked) {
        return FALSE; // the game asks the trainer anyway
    }
    if (RULE_IS(SW_CAN_SWITCH_WHILE_CHARGING_COM, YES_TRAINERS_IGNORE_EVERY_LOCK)) {
        return TRUE;
    }
    if (RULE_IS(SW_CAN_SWITCH_WHILE_CHARGING_COM, NOT_IN_RAGE_THRASH_BIDE)) {
        return !raging && !locked && !(mon->immobilizedReason & IMMOBILIZED_BIDING);
    }
    if (RULE_IS(SW_CAN_SWITCH_WHILE_CHARGING_COM, NOT_IN_A_RECHARGE_THRASH_CHARGE)) {
        return !recharging && !locked && !(mon->immobilizedReason & IMMOBILIZED_TRAPPING);
    }
    return FALSE;
}

// BattleScene_TriggerCpuChoice: the computer's choice (0-3 a move, above that a switch), made to fit the rules
s32 PortRule_ComAction(s32 action, ActivePokemon* opponent) {
    BattleMonRuntime* mon = RuntimeOf(opponent == sActivePokemon[0]);
    s32 may = TRUE;

    if (action < 4) {
        return action;
    }
    if (RULE_IS(SW_CAN_SWITCH_WHILE_CHARGING_COM, NOT_IN_RAGE_THRASH_BIDE)) {
        may = !(mon->immobilizedReason & IMMOBILIZED_BIDING);
    } else if (RULE_IS(SW_CAN_SWITCH_WHILE_CHARGING_COM, NOT_IN_A_RECHARGE_THRASH_CHARGE)) {
        may = !(mon->immobilizedReason & IMMOBILIZED_TRAPPING);
    }
    if (may && !PortRule_MayNotSwitch(mon)) {
        return action;
    }
    return BattleAI_ChooseMoveWithoutSwitch();
}

static s32 HasHealthyPartner(ActivePokemon* pokemon) {
    TeamRoster* roster = pokemon->sessionTeams->tagTeamMember[0];
    s32 i;

    for (i = 0; i < roster->numberOfPokemonBrought; i++) {
        if (i != pokemon->state.rosterIndex && roster->pokemonPicked[i].hp != 0) {
            return !PortRule_MayNotSwitch(&pokemon->state.runtime);
        }
    }
    return FALSE;
}

// The game found no move with PP (pp: 0) or some. Where PP Ups are read as PP while a move is disabled, a player with a
// Pokémon to switch to gets no Struggle.
s32 PortRule_UsableMoves(ActivePokemon* pokemon, s32 pp) {
    BattleMonRuntime* mon = &pokemon->state.runtime;
    s32 i;

    if (pp != 0 || mon->disabledMoveState == 0 || IsCom(mon) ||
        !RULE_IS(ORDER_FORCED_STRUGGLE, WHEN_NO_USABLE_MOVE_HAS_PP) || !HasHealthyPartner(pokemon)) {
        return pp;
    }
    for (i = 0; i < 4; i++) {
        if ((mon->disabledMoveState >> 4) != i && mon->moves[i] != 0) {
            pp |= mon->pp[i];
        }
    }
    return pp;
}

// The slot that stands for Struggle (4), or the first slot: there it only becomes Struggle without PP, and a disabled
// first move with PP costs the turn
s32 PortRule_StruggleSlot(BattleMonRuntime* mon) {
    return (RULE_IS(ORDER_FORCED_STRUGGLE, WHEN_NO_MOVE_HAS_PP) && (mon->pp[0] & 0x3F)) ? 0 : 4;
}
