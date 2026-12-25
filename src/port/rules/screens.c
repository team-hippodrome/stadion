// Reflect and Light Screen: how long they stand and whom they protect. The battle keeps them on the Pokémon; what
// outlasts it is kept here, per side.
#include "rule_answers.h"

#define SCREENS (UNIQUE_STATUS_LIGHT_SCREEN | UNIQUE_STATUS_REFLECT)
#define LASTS 5 // turns, the one of its use included

static s32 sTurn;
static u8 sSide[2];       // the screens of a side that keeps them
static u8 sFell[2];        // the side's Pokémon fainted, its screens are stored already
static s32 sRaised[2][2]; // the turn each was put up: Light Screen, Reflect

static s32 SideOf(const BattleMonRuntime* mon) {
    return mon == &sActivePokemon[1]->state.runtime;
}

static s32 Sides(void) {
    return RULE_IS(DMG_SCREENS_DURATION_SIDE, THE_WHOLE_SIDE_KEPT_WHEN_SWITCHING);
}

void Rules_ScreensReset(void) {
    sTurn = 0;
    sSide[0] = sSide[1] = 0;
    sFell[0] = sFell[1] = 0;
}

void PortRule_ScreenRaised(const BattleMonRuntime* user, s32 screen) {
    sRaised[SideOf(user)][screen == UNIQUE_STATUS_REFLECT] = sTurn;
}

// takes away what has stood long enough
void PortRule_ScreensTurn(void) {
    s32 side, i;

    sTurn++;
    if (!RULE_IS(DMG_SCREENS_DURATION_LENGTH, 5_TURNS)) {
        return;
    }
    for (side = 0; side < 2; side++) {
        for (i = 0; i < 2; i++) {
            u8 screen = i ? UNIQUE_STATUS_REFLECT : UNIQUE_STATUS_LIGHT_SCREEN;

            if (sTurn - sRaised[side][i] >= LASTS) {
                sActivePokemon[side]->state.runtime.uniqueStatusFlags &= ~screen;
                sSide[side] &= ~screen;
            }
        }
    }
}

// before a Pokémon is replaced, or as it faints (before its screens are taken off it)
void PortRule_ScreensLeave(ActivePokemon* pokemon, s32 fainted) {
    s32 side = pokemon == sActivePokemon[1];

    if (Sides() && !sFell[side]) {
        sSide[side] = pokemon->state.runtime.uniqueStatusFlags & SCREENS;
    }
    sFell[side] = fainted;
}

void PortRule_ScreensMeet(ActivePokemon* pokemon) {
    s32 side = pokemon == sActivePokemon[1];

    sFell[side] = FALSE;
    if (Sides()) {
        pokemon->state.runtime.uniqueStatusFlags |= sSide[side];
    }
}
