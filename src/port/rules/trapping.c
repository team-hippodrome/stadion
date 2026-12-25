// Wrap, Bind, Clamp and Fire Spin: how long, what they do to the target and to the user, and who may leave.
//
// Two kinds of hold. Where the trapping move deals its damage again, the user is locked into it
// (IMMOBILIZED_TRAPPING, the engine's own). Where the damage comes at the end of the turn, the user chooses freely and
// the hold is counted here.
#include <stdio.h>

#include "flow.h"

static struct {
    u8 turns[2];         // by the held side: the counter of a hold at the end of turns
    u8 held_at_start[2]; // held when its move was chosen, without the engine's mark
    u8 goes_on[2];       // the end of this turn began with both sides held, so this one is still due
    u8 started;          // the held side + 1: this action began its hold
} sHold;

void RuleTrap_Reset(void) {
    bzero(&sHold, sizeof(sHold));
}

void RuleTrap_Release(s32 held_side) {
    sHold.turns[held_side] = 0;
}

static s32 DamagesAtTurnEnd(void) {
    return !RULE_IS(TRAP_DAMAGE, THE_FIRST_HITS_DAMAGE_EVERY_TURN);
}

static s32 HeldByCount(s32 side) {
    return sHold.turns[side] != 0 && RuntimeOf(!side)->displayHp != 0;
}

s32 RuleTrap_Holds(s32 held_side) {
    return (RuntimeOf(!held_side)->immobilizedReason & IMMOBILIZED_TRAPPING) || HeldByCount(held_side);
}

// BattleEffect_Trap, about to start a hold: TRUE when it is done here
s32 PortRule_TrapStarts(BattleMonRuntime* user, BattleMonRuntime* target) {
    s32 side = SideOf(target);
    s32 turns; // with damage, the first hit's turn included

    if (RULE_IS(TRAP_DURATION, 2_5_TURNS_MOSTLY_2) && !DamagesAtTurnEnd()) {
        return FALSE;
    }
    if (DamagesAtTurnEnd() && HeldByCount(side)) {
        return TRUE;
    }
    if (RULE_IS(TRAP_DURATION, 2_5_TURNS_OF_DAMAGE_ALL)) {
        turns = 2 + (Battle_Random() & 3);
    } else if (RULE_IS(TRAP_DURATION, 4_OR_5_TURNS_OF_DAMAGE)) {
        turns = 4 + (Battle_Random() & 1);
    } else {
        s32 rng = Battle_Random() & 3;

        if (rng >= 2) {
            rng = Battle_Random() & 3;
        }
        turns = rng + 2;
    }
    if (DamagesAtTurnEnd()) {
        sHold.turns[side] = turns + 1; // the last step only lets go
        sHold.started = side + 1;
    } else {
        user->immobilizedReason |= IMMOBILIZED_TRAPPING;
        user->effectTurnsLeft = turns - 1;
    }
    fprintf(stderr, "[rules] a hold of %d turns\n", turns);
    return TRUE;
}

// The end of a turn: the HP the held side loses now
s32 RuleTrap_EndOfTurn(s32 held_side) {
    BattleMonRuntime* mon = RuntimeOf(held_side);
    s32 held = HeldByCount(held_side) || (sHold.goes_on[held_side] && sHold.turns[held_side] != 0);
    s32 damage;

    // Where the two holds are one step, a holder that faints from the other's still does its damage.
    if (held && HeldByCount(!held_side)) {
        sHold.goes_on[!held_side] = !RULE_IS(ORDER_END_OF_TURN_PHASES, LEECH_SEED_POISON_BURN_TRAPPING_THEN);
    }
    if (!held || --sHold.turns[held_side] == 0) {
        return 0;
    }
    damage = mon->maxHp / (RULE_IS(TRAP_DAMAGE, 1_16_OF_MAXIMUM_HP_EVERY) ? 16 : 8);
    if (damage == 0 && RULE_IS(TRAP_DAMAGE, 1_8_OF_MAXIMUM_HP_EVERY)) {
        damage = 1;
    }
    return damage;
}

static s32 StopsMoves(void) {
    return !RULE_IS(TRAP_IMMOBILIZES, MOVES_NORMALLY);
}

// BattleEffect_Substitute: the user has made one. Every game that lets a held Pokémon act ends the hold then.
void PortRule_SubstituteMade(BattleMonRuntime* user) {
    s32 side = SideOf(user);

    if (!StopsMoves()) {
        RuleTrap_Release(side);
        RuntimeOf(!side)->immobilizedReason &= ~IMMOBILIZED_TRAPPING;
    }
}

// the mark "cannot move", set as the moves are chosen
static s32 MarksHeld(void) {
    return !RULE_IS(TRAP_TRAPPED_SIDE_SELECTED_MOVE, ITS_PREVIOUS_MOVE_STAYS_SELECTED) &&
           !RULE_IS(TRAP_FREED_MIDTURN_ACTS, YES_WITH_THE_MOVE_IT_HAD);
}

s32 RuleTrap_HeldWithoutMark(s32 side) {
    return StopsMoves() && sHold.held_at_start[side];
}

// BattleScene_CollectPlayerAction and ...CpuAction: whether the held Pokémon gets no choice
s32 PortRule_HeldSkipsMenu(BattleMonRuntime* mon) {
    s32 side = SideOf(mon);
    s32 held = StopsMoves() && RuleTrap_Holds(side);

    sHold.held_at_start[side] = held && !MarksHeld();
    return held;
}

// ... and what stands as its move
s32 PortRule_HeldMove(BattleMonRuntime* mon) {
    ActivePokemonState* state = &sActivePokemon[SideOf(mon)]->state;
    s32 i;

    if (MarksHeld() || mon->usedMove == 0) {
        return 0xFF;
    }
    for (i = 0; i < 4; i++) { // the PP comes from that move, should it go off after all
        if (mon->moves[i] == mon->usedMove) {
            state->moveIndex = state->selectedMoveIndex = i;
        }
    }
    return mon->usedMove;
}

// Battle_CheckMonCanAct
s32 PortRule_CannotMove(BattleMonRuntime* mon) {
    s32 side = SideOf(mon);
    s32 cannot = StopsMoves() && (RuleTrap_Holds(side) ||
                                  (sHold.held_at_start[side] &&
                                   !RULE_IS(TRAP_FREED_MIDTURN_ACTS, YES_WITH_THE_MOVE_IT_HAD)));

    if (cannot) {
        RuleTurn_CannotMove(side);
    }
    return cannot;
}

// After each action: whether a hold that has dealt its last hit ends here already. A held Pokémon that is locked into a
// move and still to act then does so; one without a move was marked and can't.
s32 PortRule_HoldsEndAfterAction(void) {
    return RULE_IS(TRAP_ENDS, RIGHT_AFTER_ITS_LAST_HIT);
}

// The user lost its turn to full paralysis or hit itself; reason: its immobilizedReason before
void PortRule_HoldAfterLostTurn(BattleMonRuntime* user, s32 reason) {
    if (RULE_IS(TRAP_PARALYSIS_INTERRUPT, NO_THE_TRAP_CONTINUES_WHATEVER_HAPPENS)) {
        user->immobilizedReason |= reason & IMMOBILIZED_TRAPPING;
    } else {
        sHold.turns[!SideOf(user)] = 0;
    }
}

void RuleTrap_ActionBegins(void) {
    sHold.started = 0;
    sHold.goes_on[0] = sHold.goes_on[1] = 0;
}

// The move that had already begun its hold failed
void RuleTrap_MoveFailed(void) {
    if (sHold.started != 0) {
        sHold.turns[sHold.started - 1] = 0;
    }
}

// Battle_StartTurn: whether the side due to move first, held and unable to, gives the trapper its place
s32 PortRule_HeldGoesSecond(BattleMonRuntime* mon) {
    s32 lost = (mon->usedMove & 0xF0) == 0xF0;

    if (!RULE_IS(ORDER_TRAPPED_SIDE_GOES_SECOND, NORMAL_SPEED_ORDER)) {
        return lost || RuleTrap_HeldWithoutMark(SideOf(mon));
    }
    // With no damage of its own to take first, the order cannot be told apart.
    return lost && !(mon->pendingStatusCondition & (STATUS_POISON | STATUS_BURN)) &&
           !(mon->volatileStatusFlags & VOLATILE_STATUS_LEECH_SEED);
}

// whether this Pokémon is held and may not leave
s32 PortRule_MayNotSwitch(BattleMonRuntime* mon) {
    if (mon->displayHp == 0 || !RuleTrap_Holds(SideOf(mon))) {
        return FALSE;
    }
    if (RULE_IS(TRAP_CAN_SWITCH, TARGET_MAY_NOT)) {
        return TRUE;
    }
    return RULE_IS(TRAP_CAN_SWITCH, TARGET_MAY_NOT_UNLESS_GHOST) && mon->types[0] != GHOST && mon->types[1] != GHOST;
}

// BattleScene_ValidateSelectedPartyMember
s32 PortRule_SwitchRefused(ActivePokemon* pokemon) {
    if (!PortRule_MayNotSwitch(&pokemon->state.runtime)) {
        return FALSE;
    }
    BattleScene_ClearParticipantMessageBuffer(pokemon);
    BattleAnim_PlayMenuErrorSoundEffect();
    return TRUE;
}

// BattleScene_CommitPlayerSwitchAction, mon switches out of the other's hold: TRUE when that costs the holder its
// action (the switching side is marked, which ends the turn)
s32 PortRule_SwitchCancelsAction(BattleMonRuntime* mon, BattleMonRuntime* holder) {
    s32 com_holds = IsCom(holder);
    s32 side = SideOf(holder);

    if (!(holder->immobilizedReason & IMMOBILIZED_TRAPPING) || !SwitchAlwaysEndsHoldersTurn()) {
        return FALSE;
    }
    if (RULE_IS(TRAP_ON_TARGET_SWITCH, IT_ALWAYS_LOSES_ITS_ACTION) ||
        (RULE_IS(TRAP_ON_TARGET_SWITCH, A_PLAYERS_POKEMON_LOSES_ITS_TURN) && !com_holds)) {
        return TRUE;
    }
    if (!com_holds && !RULE_IS(TRAP_ON_TARGET_SWITCH, A_PLAYERS_POKEMON_REPEATS_THE_MOVE) &&
        !RULE_IS(TRAP_ON_TARGET_SWITCH, IT_LOSES_ITS_ACTION_REPEATS_IF)) {
        return FALSE;
    }
    if (mon->usedMove == 0xFF) {
        mon->usedMove = STRUGGLE; // any move: the turn goes on for the holder
    }
    if (com_holds) { // the computer is free and chooses anew
        s32 slot = BattleAI_ChooseMoveWithoutSwitch();

        holder->immobilizedReason &= ~IMMOBILIZED_TRAPPING;
        holder->usedMove = holder->moves[slot];
        sActivePokemon[side]->state.moveIndex = slot;
        sActivePokemon[side]->state.selectedMoveIndex = slot;
    }
    // a player's holder keeps the move, which now goes at the newcomer
    return FALSE;
}
