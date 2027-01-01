// Level adjustment (hippodrome-utils docs/specs/LEVEL_ADJUSTMENT.md): a Game Boy Pokémon whose level is outside a cup's
// range is levelled to fit when the player picks it, instead of being left out of the list: up to the cup's lowest
// level, or down to its highest one (in a cup with a total, to the level three Pokémon can all have: 51 for 155), but
// not below the level it can be obtained at, nor while it knows a move that would be illegal at the new level. One that
// can't be levelled down is listed too, greyed out, and a panel says why (level_adjustment.cpp). hippodrome-utils
// decides all of it (hippodrome/level_adjustment.h).
//
// Only the copy read from the cartridge changes: its level, its experience (the game works the level out from it again
// before each battle) and the stats that follow from the same DVs and stat experience. The cartridge is never written.
// A registered team keeps the level its Pokémon were picked at, as a team is registered for one cup.
//
// The same table of moves corrects the game's own legality check, whatever the setting: the battle shows the moves a
// Pokémon can't know, and their trainer's name, in pink, by Red, Blue and Yellow alone. Moves from Gold, Silver and
// Crystal brought over by trading back (TMs, egg moves, the move tutor, earlier level-up moves) count as legal.
// Compiled with the game code.
#include <stdio.h>
#include <string.h>

#include "global.h"
#include "game_state.h"
#include "src/gb_data.h"
#include "src/pokemon_stats.h"
#include "src/text_system.h"
#include "fragments/battle_engine/battle_engine.h"
#include "fragments/rental_team_selection/rental_team_selection.h"

#include "StadionPort.h"
#include "cheats.h"
#include "enhancements.h"

#include <hippodrome/level_adjustment.h>

#define SPECIES_COUNT 151

static void Rules(hu_la_rules* rules, s32 port, s32 min_level, s32 max_level, s32 total) {
    memset(rules, 0, sizeof *rules);
    rules->min_level = min_level;
    rules->max_level = max_level;
    rules->level_cap = total;
    rules->brought = 3;
    rules->jp_blue = Port_GbCartIsJapanese(port) != 0; // (Japanese Blue's in-game trades have some lower levels)
}

// The levels Rental_BuildBoxFilterIndex and Rental_CheckTeamLevelCap ask for; 0: the mode has no limits.
static s32 CupRules(hu_la_rules* rules, s32 port) {
    switch (gSessionContext.ruleCategory) {
        case 2: // Nintendo Cup '98 (the western releases' own mode 2 is the Poké Cup)
            if (JP_INTL(1, Port_NcAvailable())) {
                Rules(rules, port, 1, 30, 0);
                return 1;
            }
            break;
        case 3: // Nintendo Cup '99, or the Poké Cup
            if (JP_INTL(1, Port_NcIs99())) {
                Rules(rules, port, 1, 50, 0);
                return 1;
            }
            break;
        case 1:
            break;
        case 4:
            Rules(rules, port, 25, 30, 80);
            return 1;
        case 5:
            Rules(rules, port, 15, 20, 50);
            return 1;
        default:
            return 0;
    }
    Rules(rules, port, 50, 55, 155);
    return 1;
}

static s32 Active(s32 port) { // (Enter any Pokémon takes them at their own level)
    return Port_Enh_LevelAdjustmentEnabled() && !PortCheat_EntryFree(port);
}

static hu_la_result Adjust(const hu_la_rules* rules, BattleMon* mon) {
    const hu_la_result r = hu_la_adjust(rules, mon->species.id, mon->level, mon->moves);

    if (r.status == HU_LA_UP || r.status == HU_LA_DOWN) {
        mon->exp = Pokemon_ExpForLevel(mon->species.id, r.level);
        Pokemon_RecalcStats(mon); // (the level, from the experience, and the stats)
        mon->boxLevel = mon->level; // the Game Boy record's second copy of it
        mon->hp = mon->maxHp;
    }
    return r;
}

// ---- the screen where the player picks their Pokémon (fragment61) ----

s32 PortEnh_LevelAdjustPick(BattleMon* mon, s32 controller, s32 gb_port) {
    hu_la_rules rules;
    hu_la_result r;

    if (mon->species.id < 1 || mon->species.id > SPECIES_COUNT || !Active(controller) || !CupRules(&rules, gb_port)) {
        return PORT_LEVEL_FITS;
    }
    r = Adjust(&rules, mon);
    return (r.status == HU_LA_BLOCKED_MIN || r.status == HU_LA_BLOCKED_MOVES) ? PORT_LEVEL_BLOCKED : PORT_LEVEL_FITS;
}

// The list's Pokémon are already levelled, so one still outside the levels is one that can't be.
s32 PortEnh_LevelBlocked(s32 controller, s32 gb_port, s32 source, s32 level) {
    hu_la_rules rules;

    return gb_port < 4 && source < RENTAL_SOURCE_RENTALS && Active(controller) && CupRules(&rules, gb_port) &&
           (level < rules.min_level || level > rules.max_level);
}

static s32 MakeNote(PortEnhLevelNote* note, const BattleMon* mon, s32 from, const hu_la_result* r) {
    s32 i;

    memset(note, 0, sizeof *note);
    if (r->status == HU_LA_UNCHANGED) {
        return 0;
    }
    note->status = (r->status == HU_LA_BLOCKED_MIN)     ? PORT_LEVEL_NOTE_MIN
                   : (r->status == HU_LA_BLOCKED_MOVES) ? PORT_LEVEL_NOTE_MOVES
                                                        : PORT_LEVEL_NOTE_CHANGED;
    note->from = from;
    note->level = r->level;
    Port_TextToUtf8((const char*)mon->nickname, note->name, sizeof note->name);
    note->moveCount = r->blocking_count;
    for (i = 0; i < r->blocking_count; i++) {
        char** names = Text_GetStringTable(0x25);
        if (names != NULL) {
            Port_TextToUtf8(Text_GetString(NULL, 0, names, r->blocking[i] - 1), note->moves[i], sizeof note->moves[i]);
        }
        note->moveLevels[i] = r->blocking_level[i];
    }
    return 1;
}

static s32 sNotedSource = -1; // the Pokémon the note is for: its box and its place there
static s32 sNotedEntry;

void PortEnh_LevelAdjustReset(void) {
    sNotedSource = -1;
}

// Each frame of the pick screen: the note for the highlighted Pokémon, from its record on the cartridge.
void PortEnh_LevelAdjustFrame(void* carousel) {
    static PortEnhLevelView view;
    RentalCarouselState* c = carousel;
    unk_D_838067F0_0168_0000* cell;
    hu_la_rules rules;
    hu_la_result r;
    BattleMon mon;
    DeckHandle* deck;
    s32 entry, from;

    if (c->state != RENTAL_CAROUSEL_INPUT && c->state != RENTAL_CAROUSEL_CARD && c->state != RENTAL_CAROUSEL_ROW_SCROLL &&
        c->state != RENTAL_CAROUSEL_CURSOR_COLUMN && c->state != RENTAL_CAROUSEL_CURSOR_ROW) {
        return;
    }
    cell = &Rental_GetPage(c->topRow, c->row)->unk_0000[c->column];
    if (c->source >= RENTAL_SOURCE_RENTALS || c->gbPort >= 4 || cell->unk_004.species.id == 0 ||
        !Active(c->controllerIndex) || !CupRules(&rules, c->gbPort)) {
        return;
    }
    entry = c->sourceEntries[c->source].unk_02[cell->unk_004.rentalSlot];
    if (sNotedSource != c->source || sNotedEntry != entry) {
        view.count = 0;
        deck = (c->source == 0) ? Deck_Open(0x20, c->gbPort, 0, 0) : Deck_Open(0x21, c->gbPort, c->source - 1, 0);
        if (deck == NULL) {
            return;
        }
        if (Deck_SetCursor(deck, entry) != 0 && Deck_ReadEntries((u8*)&mon, 1, deck) == 1) {
            from = mon.level;
            r = Adjust(&rules, &mon);
            view.count = MakeNote(&view.notes[0], &mon, from, &r);
        }
        Deck_CloseAndFlush(deck);
        sNotedSource = c->source;
        sNotedEntry = entry;
    }
    Port_Enh_PublishLevels(&view);
}

// ---- Event Battle: both players' whole parties, checked again for each cup ----

static BattleMon sParty[2][6]; // as on the cartridges
static PortEnhLevelNote sPartyNotes[2][6];

void PortEnh_LevelPartyLoaded(s32 port, const BattleMon* party) {
    memcpy(sParty[port & 1], party, sizeof sParty[0]);
    memset(sPartyNotes[port & 1], 0, sizeof sPartyNotes[0]);
}

void PortEnh_LevelAdjustParty(s32 port, BattleMon* party, s32 min_level, s32 max_level, s32 total, u32 species_mask) {
    hu_la_rules rules;
    s32 i;

    Rules(&rules, port, min_level, max_level, total);
    memcpy(party, sParty[port & 1], sizeof sParty[0]); // (the last cup's levels are undone)
    memset(sPartyNotes[port & 1], 0, sizeof sPartyNotes[0]);
    if (!Active(port)) {
        return;
    }
    for (i = 0; i < 6; i++) {
        const s32 from = party[i].level;
        const s32 species = party[i].species.id;
        if (species >= 1 && species <= SPECIES_COUNT && (gSpeciesEligibilityFlags(species) & species_mask)) {
            const hu_la_result r = Adjust(&rules, &party[i]);
            MakeNote(&sPartyNotes[port & 1][i], &party[i], from, &r);
        }
    }
}

// Each frame both cards are up.
void PortEnh_LevelPartyFrame(void) {
    static PortEnhLevelView view;
    s32 pass, port, i;

    memset(&view, 0, sizeof view);
    view.event = 1;
    // what keeps the battle from starting first
    for (pass = 0; pass < 2; pass++) {
        for (port = 0; port < 2; port++) {
            for (i = 0; i < 6; i++) {
                const PortEnhLevelNote* n = &sPartyNotes[port][i];
                if (n->status != PORT_LEVEL_NOTE_NONE && (n->status == PORT_LEVEL_NOTE_CHANGED) == (pass == 1)) {
                    view.notes[view.count] = *n;
                    view.notes[view.count++].player = port + 1;
                }
            }
        }
    }
    Port_Enh_PublishLevels(&view);
}

// ---- the battle's legality check ----

void PortEnh_TradebackMoves(void* active) {
    ActivePokemon* a = active;
    const BattleMonRuntime* m = &a->state.runtime;
    s32 k;

    if (m->id < 1 || m->id > SPECIES_COUNT) {
        return;
    }
    for (k = 0; k < 4; k++) {
        const s32 level = hu_la_move_legal_level(m->id, m->moves[k]); // (-1: never)
        if (a->state.moveSlotIllegality[k] != 0 && level >= 0 && level <= m->level) {
            a->state.moveSlotIllegality[k] = 0;
        }
    }
}
