// The Enter any Pokémon cheat (cheats.h): no entry rules for the players it is ticked for, wherever a party is picked
// or registered. Their Game Boy party and boxes list every Pokémon whatever the cup's species and level limits, the
// same Pokémon can be picked again for another slot, and the cup's total level limit does not count. Compiled with the
// game code, whose checks ask PortCheat_EntryFree.
//
// The Petit and Pika Cups only have some of the species as rentals, and no cup has Mewtwo. For these players the list
// is filled up with the rest, at the level of the cup's own rentals: with the moves, DVs and stat experience they have
// as rentals in Round 2's Prime Cup, which has all but Mewtwo. Mewtwo gets Mew's DVs and stat experience, and moves
// from its own level-up list.
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "game_state.h"
#include "moves.h"
#include "pokemon.h"
#include "src/gb_data.h"
#include "fragments/rental_team_selection/rental_team_selection.h"

#include "StadionPort.h"
#include "cheats.h"

#define SPECIES_COUNT 151
#define RENTALS_MAX 256 // (a Pokémon's place in the list is kept in a byte)

static RentalRoster* sEntryRentals; // the mode's rentals and the missing ones; NULL: nothing to add

int32_t PortCheat_EntryFree(int32_t port) {
    return (Port_CheatPlayers(PORT_CHEAT_ENTER_ANY) >> (port & 3)) & 1;
}

int32_t PortCheat_EntryAny(void) {
    return Port_CheatPlayers(PORT_CHEAT_ENTER_ANY) != 0;
}

static const BattleMon* Find(const RentalRoster* roster, s32 species) {
    u32 i;

    for (i = 0; i < roster->count; i++) {
        if (roster->pokemon[i].species.id == species) {
            return &roster->pokemon[i];
        }
    }
    return NULL;
}

static void MakeMewtwo(BattleMon* mon) {
    static const u8 moves[4] = { PSYCHIC_M, AMNESIA, RECOVER, SWIFT };
    const char* name = JP_INTL(D_8006FF00[MEWTWO - 1].name, TeamSelection_GetTextFromSetA(MEWTWO));
    s32 i;

    mon->species.id = MEWTWO;
    mon->species.internalIndex = RGBY_MEWTWO;
    mon->type1 = gSpeciesData[MEWTWO - 1].type1;
    mon->type2 = gSpeciesData[MEWTWO - 1].type2;
    for (i = 0; i < 4; i++) {
        mon->moves[i] = moves[i];
        mon->pp[i] = gMoveData[moves[i] - 1].pp;
    }
    memset(mon->nickname, 0, sizeof mon->nickname);
    strncpy((char*)mon->nickname, name, 10); // (as long as a Game Boy name gets)
}

static void SetLevel(BattleMon* mon, s32 level) {
    const s32 species = mon->species.id;

    mon->level = level;
    mon->boxLevel = level; // the Game Boy record's second copy of it
    mon->exp = Pokemon_ExpForLevel(species, level);
    mon->maxHp = CalculateStatValue(1, species, mon->hpStatExp, level, mon->dvs);
    mon->attack = CalculateStatValue(2, species, mon->attackStatExp, level, mon->dvs);
    mon->defense = CalculateStatValue(3, species, mon->defenseStatExp, level, mon->dvs);
    mon->speed = CalculateStatValue(4, species, mon->speedStatExp, level, mon->dvs);
    mon->special = CalculateStatValue(5, species, mon->specialStatExp, level, mon->dvs);
    mon->hp = mon->maxHp;
}

void PortCheat_EntryRentalsLoad(const RentalRoster* roster, const RentalRoster* donor) {
    RentalRoster* all;
    s32 species;
    u32 n;
    u32 i;

    free(sEntryRentals);
    sEntryRentals = NULL;
    if (roster == NULL || donor == NULL || roster->count == 0 || roster->count > RENTALS_MAX) {
        return;
    }
    all = malloc(offsetof(RentalRoster, pokemon) + (roster->count + SPECIES_COUNT) * sizeof(BattleMon));
    if (all == NULL) {
        return;
    }
    n = roster->count;
    memcpy(all->pokemon, roster->pokemon, n * sizeof(BattleMon));
    for (species = 1; species <= SPECIES_COUNT && n < RENTALS_MAX; species++) {
        const BattleMon* from;
        BattleMon mon;

        if (Find(roster, species) != NULL) {
            continue;
        }
        from = Find(donor, (species == MEWTWO) ? MEW : species);
        if (from == NULL) {
            continue;
        }
        mon = *from;
        if (species == MEWTWO) {
            MakeMewtwo(&mon);
        }
        SetLevel(&mon, roster->pokemon[0].level); // (a cup's rentals all have the same level)
        // in Pokédex order, as the game's lists are
        for (i = n; i > 0 && all->pokemon[i - 1].species.id > species; i--) {
            all->pokemon[i] = all->pokemon[i - 1];
        }
        all->pokemon[i] = mon;
        n++;
    }
    all->count = n;
    sEntryRentals = all;
    fprintf(stderr, "[cheats] Enter any Pokémon: %u rentals at L%d (the mode has %u)\n", (unsigned)n,
            roster->pokemon[0].level, (unsigned)roster->count);
}

RentalRoster* PortCheat_EntryRentals(RentalRoster* roster, int32_t port) {
    return (sEntryRentals != NULL && PortCheat_EntryFree(port)) ? sEntryRentals : roster;
}
