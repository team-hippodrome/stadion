// PP: which slot pays (Battle_DecrementPP), and Transform's copies.
#include "rule_answers.h"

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
    if (selected >= 4 && !(RULE_IS(TRAP_PP_SLOT_AFTER_MENU, THE_SLOT_HIGHLIGHTED_IN_THE_MENU) &&
                           RULE_IS(TRAP_PP_SLOT_4_WRITE, YES_A_FIFTH_SLOT_CAN_BE))) {
        return -1;
    }
    return selected;
}

// whether a slot's PP count when the game looks for a usable move. Transform leaves the old PP in the slots that get
// no move.
s32 PortRule_SlotHasPp(s32 move) {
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
