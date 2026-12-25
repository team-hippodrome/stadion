// PP: which slot pays (Battle_DecrementPP), and Transform's copies.
#include <string.h>

#include "rule_answers.h"
#include "StadionPort.h"
#include "src/gb_data.h"

static u8 sReleased; // this action is the second turn of a move whose PP the first one paid
static s32 NeverPays(s32 side);

// selected: the slot highlighted in the menu. That is another one, or 4 for "no usable move", when a trapping move
// starts anew by itself. The answer 4 changes the byte behind the four PP, which is harmless.
s32 PortRule_PpSlot(BattleMonRuntime* user, s32 selected) {
    if (RULE_IS(TRAP_PP_SLOT_AFTER_MENU, THE_TRAPPING_MOVES_OWN_SLOT) &&
        user->moveCache.effect == EFFECT_TRAPPING) {
        s32 slot;

        for (slot = 0; slot < 4; slot++) {
            if (user->moves[slot] == user->usedMove) {
                return slot;
            }
        }
    }
    if (sReleased || NeverPays(user == &sActivePokemon[1]->state.runtime)) {
        return -1;
    }
    if (selected < 4 && (user->pp[selected] & 0x3F) == 0 && RULE_IS(PP_UNDERFLOW, NO_PP_NEVER_GOES_BELOW_0)) {
        return -1;
    }
    if (selected >= 4 && !(RULE_IS(TRAP_PP_SLOT_AFTER_MENU, THE_SLOT_HIGHLIGHTED_IN_THE_MENU) &&
                           RULE_IS(TRAP_PP_SLOT_4_WRITE, YES_A_FIFTH_SLOT_CAN_BE))) {
        return -1;
    }
    return selected;
}

extern s32 PortRule_MoveBanned(s32 move);

// whether a slot's PP count when the game looks for a usable move. Transform leaves the old PP in the slots that get
// no move.
s32 PortRule_SlotHasPp(s32 move) {
    if (PortRule_MoveBanned(move)) {
        return FALSE;
    }
    return move != 0 || RULE_IS(PP_TRANSFORM_BLANK_SLOTS, OLD_PP_STAYS_AND_CAN_BLOCK);
}

// The PP that Metronome and Mirror Move give back: whether the party's Pokémon gets it although its copy paid
s32 PortRule_TransformedRefundsPartyPp(void) {
    return RULE_IS(SM_TRANSFORM_RESTORES_PP, YES_1_PP_PER_CALLED_MOVE);
}

// Disable passes over a player's move without PP. It looks at the byte with the PP Ups, but gives up only when all PP
// are gone.
static s32 DisableLooksAtPp(BattleMonRuntime* target) {
    return RULE_IS(SM_DISABLE_PP_CHECK_SIDE, YES_ON_A_COM_POKEMON) && !IsCom(target);
}

s32 PortRule_DisableSkips(BattleMonRuntime* target, s32 slot) {
    return DisableLooksAtPp(target) && target->pp[slot] == 0;
}

s32 PortRule_DisableFindsNoPp(BattleMonRuntime* target) {
    s32 slot;

    for (slot = 0; slot < 4; slot++) {
        if (target->moves[slot] != 0 && (target->pp[slot] & 0x3F) != 0) {
            return FALSE;
        }
    }
    return DisableLooksAtPp(target);
}

// ---- paying ----

static s32 NeverPays(s32 side) {
    return RULE_IS(PP_AI_PP, NO_ITS_PP_NEVER_RUNS_OUT) && IsCom(&sActivePokemon[side]->state.runtime);
}

void PortRule_PpActionStarts(void) {
    sReleased = FALSE;
}

s32 PortRule_RagePaysPp(void) {
    return RULE_IS(PP_LOCKED_MOVE_PP_RAGE, 1_PP_EVERY_TURN);
}

// the first turn of a two-turn move
void PortRule_ChargeTurnPp(void) {
    if (RULE_IS(PP_LOCKED_MOVE_PP_TWO_TURN, ON_THE_CHARGE_TURN)) {
        Battle_DecrementPP(sBattleScene.scene->actingSide);
    }
}

void PortRule_ChargeReleased(void) {
    sReleased = RULE_IS(PP_LOCKED_MOVE_PP_TWO_TURN, ON_THE_CHARGE_TURN);
}

// whether the slot keeps its count of 0: Metronome and Mirror Move get back nothing that was not paid
s32 PortRule_PpNotGivenBack(void) {
    return NeverPays(sBattleScene.scene->actingSide);
}

// the slot that this use of a move would pay, or -1
static s32 SlotThatPays(s32 side) {
    BattleMonRuntime* user = &sActivePokemon[side]->state.runtime;
    s32 slot = sActivePokemon[side]->state.selectedMoveIndex;

    if (slot >= 4 || user->usedMove == STRUGGLE || (user->immobilizedReason & 7) || sReleased || NeverPays(side) ||
        ((user->volatileStatusFlags & VOLATILE_STATUS_RAGE) && !PortRule_RagePaysPp())) {
        return -1;
    }
    return slot;
}

static s32 IsEmpty(s32 side) {
    s32 slot = SlotThatPays(side);

    return slot >= 0 && (sActivePokemon[side]->state.runtime.pp[slot] & 0x3F) == 0;
}

// As the turn starts: the chosen move has no PP left
void PortRule_ReplaceEmptyMove(void) {
    if (RULE_IS(PP_ZERO_CHECK_MISSING, STRUGGLE_IS_USED_INSTEAD) && !(sBattleUser->immobilizedReason & IMMOBILIZED_CHARGING) &&
        IsEmpty(sBattleScene.scene->actingSide)) {
        sBattleUser->usedMove = STRUGGLE;
    }
}

// The move is about to be carried out. TRUE: it has nothing to pay with and fails
s32 PortRule_FailsForLackOfPp(void) {
    if (!(RULE_IS(PP_ZERO_CHECK_MISSING, STRUGGLE_IS_USED_INSTEAD) ||
          RULE_IS(PP_ZERO_CHECK_MISSING, THE_MOVE_FAILS_FOR_LACK)) ||
        !IsEmpty(sBattleScene.scene->actingSide)) {
        return FALSE;
    }
    sBattleUser->volatileStatusFlags &= ~VOLATILE_STATUS_RAGE;
    if (RULE_IS(PP_ZERO_CHECK_MISSING, STRUGGLE_IS_USED_INSTEAD)) { // a move that went on by itself
        sBattleUser->usedMove = STRUGGLE;
        Battle_LoadMoveCache();
        return FALSE;
    }
    sBattleUser->immobilizedReason &= ~(IMMOBILIZED_CHARGING | IMMOBILIZED_SEMI_INVULNERABLE);
    Battle_QueueMoveCategoryUsedMessage();
    sBattleScene.scene->moveEffectKind = MOVE_PRESENTATION_NO_ACTION;
    sBattleMessageQueues->buffer[1][0] = 0;
    strncpy((char*)&sBattleMessageQueues->buffer[1][1], Port_TextPortString("PORT_RULE_NO_PP_LEFT"), 0x3E);
    sBattleMessageQueues->buffer[1][0x3F] = 0;
    return TRUE;
}

// ---- PP Ups ----

s32 PortRule_MaxPp(s32 base, s32 ups) {
    s32 step = base / 5;

    if (step > 7 && !RULE_IS(PP_PP_UP, ONE_FIFTH_OF_BASE_PP_NO_LIMIT_40_BECOMES_64)) {
        step = 7;
    }
    base += step * ups;
    return base > 63 ? 63 : base; // the count has six bits
}

// which of the PP byte's bits say that the move still has PP, when the player's menu looks for one
s32 PortRule_PpBitsCounted(void) {
    return RULE_IS(PP_STRUGGLE_COUNTS_PPUP_BITS, YES_A_MOVE_WITH_PP_UPS) ? 0xFF : 0x3F;
}

// A battle starts. The party's Pokémon that are full get the PP of the rules.
void Pp_FillParties(void) {
    s32 side, member, i, slot;

    if (!RULE_IS(PP_PP_UP_LEVEL, ALWAYS_3) && !RULE_IS(PP_PP_UP, ONE_FIFTH_OF_BASE_PP_NO_LIMIT_40_BECOMES_64)) {
        return;
    }
    for (side = 0; side < 2; side++) {
        for (member = 0; member < 2; member++) {
            TeamRoster* roster = gSessionContext.battleSides[side].tagTeamMember[member];

            if (roster == NULL) {
                continue;
            }
            for (i = 0; i < 6; i++) {
                BattleMon* mon = &roster->pokemonPicked[i];

                for (slot = 0; slot < 4; slot++) {
                    s32 move = mon->moves[slot];
                    s32 ups = mon->pp[slot] >> 6;
                    s32 base, step;

                    if (move == 0 || move > STRUGGLE) {
                        continue;
                    }
                    base = gMoveData[move - 1].pp;
                    step = base / 5 > 7 ? 7 : base / 5; // as this game fills them
                    if ((mon->pp[slot] & 0x3F) != ((base + step * ups) & 0x3F)) {
                        continue;
                    }
                    if (RULE_IS(PP_PP_UP_LEVEL, ALWAYS_3)) {
                        ups = 3;
                    }
                    mon->pp[slot] = (ups << 6) | PortRule_MaxPp(base, ups);
                }
            }
        }
    }
}
