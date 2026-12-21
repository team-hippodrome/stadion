// Better rental navigation (hippodrome-utils docs/specs/BETTER_RENTAL_NAVIGATION.md): more buttons on the screen where
// the player picks their Pokémon from the rentals or a Game Boy's boxes (fragment61: the team tray above, the carousel
// of Pokémon below), for a battle or a registered team. The party slot the next pick goes into is the "hovered" one:
//   A        puts the Pokémon into the hovered slot after its card is confirmed (the game's own), a filled one too
//   B        removes the hovered Pokémon and closes the gap; on the empty slot, the last one; with none left, leaves
//   Start    enters with the party as it is, from as many Pokémon as the rules bring to a battle
//   Z / LZ   hover the next / previous slot
//   C-Up / C-Down  one page (four rows) up / down
//   C-Right  the list from A to Z, and back to the game's order
//   C-Left   trainer memory (memory_screen.c)
// L and R (the box) are the game's own. Paging, the slot's steps, the removal and the order are hippodrome-utils'
// (hippodrome/rental_nav.h). The game's functions call the hooks here, which leave everything to the game
// while the setting is off. Compiled with the game code.
#include "fragments/rental_team_selection/rental_team_selection.h"
#include "src/audio_sfx.h"
#include "src/controller.h"
#include "src/pokemon_stats.h"
#include "src/save_data.h"

#include "StadionPort.h"
#include "enhancements.h"

#include <hippodrome/rental_nav.h>

#define SLOT_HOVERED 0x80000000 // the tray slot's flag: the next pick goes into it (it does not count as chosen)
#define SLOTS 6
#define COLUMNS 3
#define PAGE_ROWS 4
#define PAGE_TICKS 8 // as long as a change of box

// states of the carousel (unk_00001) and of the tray (unk_0001)
#define CAROUSEL_NOT_YET_IN 1
#define CAROUSEL_HIDDEN 2
#define CAROUSEL_INPUT 3
#define CAROUSEL_SETTLED 4
#define CAROUSEL_SLIDE_OUT 6
#define CAROUSEL_BOX_SLIDE 7
#define CAROUSEL_CARD 0xB
#define TRAY_PICKING 3
#define TRAY_CONFIRM 7
#define TRAY_CONFIRM_REGISTER 0xE
#define TRAY_LEVEL_CAP 0xF

static s32 On(void) {
    return Port_Enh_BetterRentalNavigationEnabled();
}

int PortEnh_RentalNavEnabled(void) {
    return On();
}

// ---- the list from A to Z ----

#define SORT_MAX 256 // (a place fits the byte the game keeps it in, rentalSlot)

static s32 sSorted;
static s32 sPageRows; // the rows a page change moves by (negative: up)
static s32 sOrder[SORT_MAX]; // the place in the list -> the place in the game's order
static s32 sOrderCount;
static s32 sOrderSource = -1; // the box it is for

static s32 SourceCount(RentalCarouselState* c) {
    if (c->unk_00005 < RENTAL_SOURCE_RENTALS) {
        return c->unk_0001C[c->unk_00005].unk_00;
    }
    return (c->unk_0013C != NULL) ? (s32)c->unk_0013C->unk_00 : 0;
}

// The names as the list shows them (a box's are the Pokémon's nicknames).
static void BuildOrder(RentalCarouselState* c) {
    static char names[SORT_MAX][PORT_ENH_TEXT];
    const char* list[SORT_MAX];
    const s32 source = c->unk_00005;
    const s32 count = SourceCount(c);
    const s32 n = (count < SORT_MAX) ? count : SORT_MAX;
    s32 i;

    sOrderSource = source;
    sOrderCount = n;
    if (source < RENTAL_SOURCE_RENTALS) {
        DeckHandle* deck = NULL;
        BattleMon mon;
        if (c->unk_00004 < 4) {
            deck = (source == 0) ? Deck_Open(0x20, c->unk_00004, 0, 0) : Deck_Open(0x21, c->unk_00004, source - 1, 0);
        }
        for (i = 0; i < n; i++) {
            mon.nickname[0] = '\0';
            if (deck != NULL && Deck_SetCursor(deck, c->unk_0001C[source].unk_02[i]) != 0) {
                Deck_ReadEntries((u8*)&mon, 1, deck);
            }
            Port_TextToUtf8((const char*)mon.nickname, names[i], PORT_ENH_TEXT);
        }
        if (deck != NULL) {
            Deck_CloseAndFlush(deck);
        }
    } else {
        for (i = 0; i < n; i++) {
            Port_TextToUtf8((const char*)c->unk_0013C->unk_04[i].nickname, names[i], PORT_ENH_TEXT);
        }
    }
    for (i = 0; i < n; i++) {
        list[i] = names[i];
    }
    hu_rn_sort_order(list, n, sOrder);
}

void PortEnh_RentalNavReset(void) {
    sSorted = 0;
    sPageRows = 0;
    sOrderSource = -1;
}

void PortEnh_RentalNavPrepareRow(void* carousel) {
    RentalCarouselState* c = carousel;
    if (sSorted && sOrderSource != c->unk_00005) {
        BuildOrder(c);
    }
}

int PortEnh_RentalNavIndex(int i) {
    return (sSorted && i >= 0 && i < sOrderCount) ? sOrder[i] : i;
}

int PortEnh_RentalNavSorted(void) {
    return sSorted;
}

static void ToggleSort(RentalCarouselState* c) {
    unk_D_838067F0_0168* page;
    s32 i;

    Audio_PlaySoundEffectById(SFX_PAGE_CHANGE);
    sSorted = !sSorted;
    sOrderSource = -1;
    // the list slides in from its top, as a change of box does (Rental_CarouselNextBox)
    c->unk_00140 = page = Rental_GetPage(c->unk_00140, PAGE_ROWS);
    c->unk_00006 = 0;
    c->unk_0000C = 0;
    c->unk_0000E = 0;
    for (i = 0; i < PAGE_ROWS; i++) {
        Rental_FillPageFromRoster(c, page, i, c->unk_0013C);
        page = page->unk_2688;
    }
    c->unk_00018 = 0;
    c->unk_0001A = PAGE_TICKS;
    c->unk_00001 = CAROUSEL_BOX_SLIDE;
}

// ---- pages ----

static void MovePage(RentalCarouselState* c, s32 direction) {
    const s32 count = SourceCount(c);
    const s32 cell = (c->unk_00006 + c->unk_0000E) * COLUMNS + c->unk_0000C;
    hu_rn_grid from, to;
    s32 by, i;

    if (count <= 0) {
        return;
    }
    from.first_row = c->unk_00006;
    from.cursor = cell;
    to = hu_rn_page(from, count, COLUMNS, PAGE_ROWS, direction);
    if (to.first_row == c->unk_00006 && to.cursor == cell) {
        return;
    }
    by = to.first_row - c->unk_00006;
    c->unk_0000C = to.cursor % COLUMNS;
    c->unk_0000E = to.cursor / COLUMNS - to.first_row;
    Audio_PlaySoundEffectById(SFX_MENU_SCROLL);
    if (by == 0) {
        return; // the first or the last page already: only the cursor moved
    }
    if (by > 0) {
        for (i = 0; i < by; i++) {
            Rental_FillPageFromRoster(c, Rental_GetPage(c->unk_00140, PAGE_ROWS + i), c->unk_00006 + PAGE_ROWS + i,
                                      c->unk_0013C);
        }
        c->unk_00140 = Rental_GetPage(c->unk_00140, by);
    } else {
        c->unk_00140 = Rental_GetPage(c->unk_00140, ARRAY_COUNT(c->unk_00148) + by);
        for (i = 0; i < -by; i++) {
            Rental_FillPageFromRoster(c, Rental_GetPage(c->unk_00140, i), to.first_row + i, c->unk_0013C);
        }
    }
    c->unk_00006 = to.first_row;
    sPageRows = by;
    c->unk_00018 = 0;
    c->unk_0001A = (by > 0) ? PAGE_TICKS : -PAGE_TICKS;
    c->unk_00001 = PORT_CAROUSEL_PAGE_SLIDE;
}

// The rows on screen while a page slides: the first page to draw, how many, and how far (in 1/8 rows) the first one is
// above the list's top.
void* PortEnh_RentalNavPageRows(void* carousel, int* count, int* above) {
    RentalCarouselState* c = carousel;
    if (sPageRows > 0) {
        *count = PAGE_ROWS + sPageRows;
        *above = sPageRows * c->unk_00018;
        return Rental_GetPage(c->unk_00140, ARRAY_COUNT(c->unk_00148) - sPageRows);
    }
    *count = PAGE_ROWS - sPageRows;
    *above = -sPageRows * (PAGE_TICKS + c->unk_00018);
    return c->unk_00140;
}

// The scroll bar's row, in 1/8 rows, while a page slides.
int PortEnh_RentalNavPageScroll(void* carousel) {
    RentalCarouselState* c = carousel;
    const s32 ticks = (c->unk_00018 < 0) ? -c->unk_00018 : c->unk_00018;
    return (c->unk_00006 + c->unk_0000E) * PAGE_TICKS - sPageRows * (PAGE_TICKS - ticks);
}

// ---- the party slots ----

static s32 Hovered(RentalTeamTray* t) {
    return t->unk_0010 + t->unk_0012 * 3;
}

static void SetHovered(RentalTeamTray* t, s32 slot) {
    t->unk_0010 = slot % 3;
    t->unk_0012 = slot / 3;
}

static void Unflag(RentalTeamTray* t, s32 slot) {
    t->unk_0030[slot].raw = (t->unk_0030[slot].unk_004.species.id != 0) ? (s32)(t->unk_0030[slot].raw & ~SLOT_HOVERED)
                                                                        : 0;
}

// The slot after the last Pokémon (the last slot of a full party).
void PortEnh_RentalNavHoverEnd(void* tray) {
    RentalTeamTray* t = tray;
    if (On()) {
        SetHovered(t, (t->unk_0006 < SLOTS) ? t->unk_0006 : SLOTS - 1);
    }
}

// As many as the rules bring to a battle: Free Battle and Vs. Mewtwo take a party of any size (as the game's own Start
// there, Rental_ClearCurrentSlotSelection), the others three.
static s32 PartyMinimum(void) {
    return (gSessionContext.ruleCategory == 0 || gSessionContext.mode == SESSION_MODE_VS_MEWTWO) ? 1 : 3;
}

int PortEnh_RentalNavShowsEntry(void* tray) {
    RentalTeamTray* t = tray;
    return t->unk_0004 != 0 && t->unk_0006 >= PartyMinimum();
}

// The hovered slot is marked while the list is up (not once it has slid out, as for the registered teams).
int PortEnh_RentalNavShowsHovered(void* tray) {
    RentalTeamTray* t = tray;
    const s32 list = (t->unk_4D40 != NULL) ? t->unk_4D40->unk_00001 : CAROUSEL_HIDDEN;
    return On() && t->unk_0001 == TRAY_PICKING && list != CAROUSEL_NOT_YET_IN && list != CAROUSEL_HIDDEN &&
           list != CAROUSEL_SLIDE_OUT;
}

static void MoveHovered(RentalTeamTray* t, s32 by) {
    const s32 from = Hovered(t);
    const s32 to = hu_rn_hover_step(from, by, t->unk_0006, SLOTS, false);

    if (to == from) {
        return;
    }
    Unflag(t, from);
    SetHovered(t, to);
    t->unk_0030[to].raw |= SLOT_HOVERED;
    t->unk_0008 = SLOTS;
    Audio_PlaySoundEffectById(SFX_MENU_SCROLL);
}

static void RemoveHovered(RentalTeamTray* t) {
    const s32 slot = Hovered(t);

    hu_rn_remove_slot(t->unk_0030, SLOTS, sizeof t->unk_0030[0], slot);
    t->unk_0030[SLOTS - 1].unk_004.species.id = 0;
    t->unk_0030[SLOTS - 1].raw = 0;
    t->unk_0030[slot].raw |= SLOT_HOVERED;
    t->unk_0006--;
    t->unk_0008 = SLOTS;
    Audio_PlaySoundEffectById(SFX_MENU_BACK);
}

static void EnterParty(RentalCarouselState* c, RentalTeamTray* t) {
    if (t->unk_0006 < PartyMinimum()) {
        Audio_PlaySoundEffectById(SFX_MENU_ERROR);
        return;
    }
    // as Rental_ClearCurrentSlotSelection and Rental_CarouselStartPressed, with the level check of a full party
    Unflag(t, Hovered(t));
    t->unk_0004 = 0;
    t->unk_0008 = t->unk_0006;
    if (Rental_CheckTeamLevelCap(t) != 0) {
        t->unk_0001 = TRAY_LEVEL_CAP;
    } else {
        t->unk_0001 = (t->unk_0000 == 0) ? TRAY_CONFIRM : TRAY_CONFIRM_REGISTER;
    }
    c->unk_00001 = CAROUSEL_SETTLED;
    Audio_PlaySoundEffectById(SFX_MENU_CONFIRM);
}

// ---- the buttons ----

int PortEnh_RentalNavInput(void* carousel) {
    RentalCarouselState* c = carousel;
    RentalTeamTray* t = c->unk_13608;
    Controller* cont = &gControllers[c->unk_00003];

    if (!On() || t->unk_0001 != TRAY_PICKING) {
        return 0;
    }
    t->unk_0003 = 2; // the tray is drawn with the list, every frame
    if (BTN_IS_PRESSED(cont, BTN_A)) {
        return 0;
    }
    if (BTN_IS_PRESSED(cont, BTN_B)) {
        if (t->unk_0030[Hovered(t)].unk_004.species.id == 0) {
            return 0; // the game's own: the last Pokémon goes, or with none left the screen closes
        }
        RemoveHovered(t);
    } else if (BTN_IS_PRESSED(cont, BTN_START)) {
        EnterParty(c, t);
    } else if (BTN_IS_PRESSED(cont, BTN_CRIGHT)) {
        ToggleSort(c);
    } else if (BTN_IS_PRESSED(cont, BTN_CUP)) {
        MovePage(c, -1);
    } else if (BTN_IS_PRESSED(cont, BTN_CDOWN)) {
        MovePage(c, 1);
    } else if (BTN_IS_PRESSED(cont, BTN_Z)) {
        MoveHovered(t, 1);
    } else if (Port_ContLZ(c->unk_00003, 1)) {
        MoveHovered(t, -1);
    } else {
        return 0;
    }
    return 1;
}

// Before the controllers are read: LZ is this screen's own while the list takes buttons (Z everywhere else).
void PortEnh_RentalNavBeforePoll(void* carousel) {
    RentalCarouselState* c = carousel;
    if (On() && c->unk_00001 >= CAROUSEL_INPUT && c->unk_00001 != CAROUSEL_CARD) {
        PortEnh_LZClaim(c->unk_00003);
    }
}

// After the controllers are read, each frame: trainer memory opens with C-Left while the list takes buttons.
void PortEnh_RentalNavFrame(int list_ready) {
    if (On()) {
        PortEnh_MemoryScreenPickFrame(list_ready);
    }
}

void PortEnh_RentalNavEnd(void) {
    PortEnh_MemoryScreenEnd();
}
