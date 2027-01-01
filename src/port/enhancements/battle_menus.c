// Two enhancements on the battle's command menus (hippodrome-utils docs/specs), both on by default. Compiled with the
// game code: they read the battle structs and draw with the battle HUD's own panels, font and sounds.
//
// Mid-battle move description (MIDBATTLE_MOVE_DESCRIPTION): in the fight menu, holding a D-pad direction shows the
// move on the C button of that direction (Up = C-Up, Right = C-Right, Down = C-Down, Left = C-Left): its type, power,
// accuracy and description, with the labels and text the Pokémon Lab's move details use (textdata tables 6, 0x26 and
// 0xB, so a chosen text language translates them too). The C buttons still pick the move. The window sits under the
// side's menu bar, or beside the move list while R shows it.
//
// Order queueing (ORDER_QUEUEING): while the turn plays out, Z opens a copy of the command menu: A the moves, B the
// party, then the game's own pick buttons (moves: the C buttons; party: C-Up / C-Right / C-Down with three brought,
// C-Up C-Left B C-Right C-Down A with six) queue the order, L goes back a step and Z closes it and drops the order.
// When the side's next command menu comes up the order is entered for it by pressing the same buttons the player
// would, so the game checks it as usual: the menu opens on the first frame and the order is picked on frame
// kQueuePickTimer of the command phase. The COM locks its own order in at frame 90, or at frame 10 once the player has
// picked (BattleScene_ApplyCpuChoice), so a pick on frame 9 starts the turn exactly as early as mashing the buttons
// does, and the frames before it are the time Z has to take the order back. An order that can no longer be given (the
// Pokémon fainted, is asleep, frozen or locked into a move, the move has no PP left or is disabled, the party member
// fainted) is dropped. After the side's Pokémon fainted, the order can be queued as soon as the replacement is picked:
// it is for the replacement (its moves show) while it is sent out. Only in battles against the COM: with a human on
// both sides the window would show your next order on the shared screen.
#include <stdio.h>
#include <string.h>

#include "global.h"
#include "game_state.h"
#include "variables.h"
#include "moves.h"
#include "status.h"
#include "src/gb_data.h"
#include "src/graphics_textures.h"
#include "src/status_icons.h"
#include "src/text_system.h"
#include "src/ui_graphics.h"
#include "fragments/battle_engine/battle_engine.h"

#include "StadionPort.h"
#include "enhancements.h"
#include "battle_enhancements.h"

#include <hippodrome/move_description.h>
#include <hippodrome/order_queue.h>
#include <hippodrome/window_anim.h>

static const u16 kMoveButton[4] = { BTN_CUP, BTN_CRIGHT, BTN_CDOWN, BTN_CLEFT }; // slot -> C button
static const u16 kSwitch3[3] = { BTN_CUP, BTN_CRIGHT, BTN_CDOWN };               // party slot -> button
static const u16 kSwitch6[6] = { BTN_CUP, BTN_CLEFT, BTN_B, BTN_CRIGHT, BTN_CDOWN, BTN_A };

static u32 sFrame; // counts the battle's HUD frames

// ---- shared helpers ----

static s32 SideOf(ActivePokemon* a) {
    return BattleScene_GetParticipantSideIndex(a) != 0;
}

static s32 IsHumanSide(ActivePokemon* a) {
    // one human trainer on the side (not a COM: isHuman bit 1; not Free Battle's two-player team)
    return !PortEnh_BattleIsDemo() && a != NULL && a->teamRoster != NULL && !(a->teamRoster->isHuman & 2) &&
           a->sessionTeams != NULL && a->sessionTeams->tagTeamSize == 1;
}

static s32 QueueAllowed(ActivePokemon* a, ActivePokemon* foe) {
    return IsHumanSide(a) && foe != NULL && foe->teamRoster != NULL && (foe->teamRoster->isHuman & 2);
}

static TeamRoster* TeamOf(ActivePokemon* a) {
    return a->sessionTeams->tagTeamMember[a->thumbnail.tagTeam];
}

static s32 PortOf(ActivePokemon* a) { // the side's menu colour (its controller port), as the HUD picks it
    s32 port = TeamOf(a)->controllerPort;
    return (port >= 0 && port < 4) ? port : 0;
}

static s32 MoveUsable(ActivePokemon* a, s32 slot) { // a move the C button can pick (BattleScene_SelectMoveFromButtons)
    u8 m = a->state.runtime.moves[slot];
    return m != 0 && m < STRUGGLE + 1;
}

// The party slot of the replacement that is on its way in: the side's Pokémon fainted, the replacement was picked
// (BattleScene_HandlePlayerForcedActionState), and the battle has not loaded it yet (Battle_LoadOwnerModelForSwitchIn
// clears replacementState and BattleScene_RebindParticipantTeamMember sets rosterIndex). Until then the side's
// ActivePokemon still describes the fainted Pokémon. -1 when no replacement is on its way.
static s32 IncomingSlot(ActivePokemon* a) {
    const ActivePokemonState* st = &a->state;
    TeamRoster* team = a->sessionTeams->tagTeamMember[0];
    s32 slot = (s32)st->actionChosen;
    if (st->replacementState != 0x10 || st->selectedCommandOption != 3 || slot < 0 ||
        slot >= team->numberOfPokemonBrought || slot == st->rosterIndex || team->pokemonPicked[slot].hp == 0) {
        return -1;
    }
    return slot;
}

// The Pokémon a queued order is for: the replacement on its way in, else the one that is out.
static s32 OrderMon(ActivePokemon* a) {
    s32 in = IncomingSlot(a);
    return (in >= 0) ? in : a->state.rosterIndex;
}

// The order's Pokémon's moves and PP (a replacement on its way in: its party record's; it comes in with no move
// disabled).
static void OrderMoves(ActivePokemon* a, u8 moves[4], u8 pp[4], u8* disabled) {
    s32 in = IncomingSlot(a);
    s32 i;
    if (in >= 0) {
        const BattleMon* mon = &a->sessionTeams->tagTeamMember[0]->pokemonPicked[in];
        for (i = 0; i < 4; i++) {
            moves[i] = mon->moves[i];
            pp[i] = mon->pp[i];
        }
        *disabled = 0;
        return;
    }
    for (i = 0; i < 4; i++) {
        moves[i] = a->state.runtime.moves[i];
        pp[i] = a->state.runtime.pp[i];
    }
    *disabled = a->state.runtime.disabledMoveState;
}

static s32 MoveLegal(ActivePokemon* a, s32 slot) { // and that BattleScene_ValidateSelectedMove takes
    u8 moves[4], pp[4], flags;
    if (slot < 0 || slot > 3) {
        return 0;
    }
    OrderMoves(a, moves, pp, &flags);
    if (moves[slot] == 0 || moves[slot] >= STRUGGLE + 1 || !(pp[slot] & 0x3F)) {
        return 0;
    }
    return !((flags & 0xF) && ((flags >> 4) == slot));
}

static s32 SwitchLegal(ActivePokemon* a, s32 slot) { // a party member BattleScene_HandlePartySlotCursorInput sends in
    TeamRoster* team = a->sessionTeams->tagTeamMember[0];
    return slot >= 0 && slot < team->numberOfPokemonBrought && team->pokemonPicked[slot].hp != 0 &&
           slot != OrderMon(a);
}

// The side's menu gradient (a window of the battle menus' own colours)
static void MenuRect(s32 port, s32 x, s32 y, s32 w, s32 h) {
    u8 top[3], bottom[3];
    Color_RGB8 c0, c1;
    BattleHud_PortMenuColors(port, top, bottom);
    c0.r = top[0];
    c0.g = top[1];
    c0.b = top[2];
    c1.r = bottom[0];
    c1.g = bottom[1];
    c1.b = bottom[2];
    Battle_DrawGradientRectWrapper(x, y, w, h, &c0, &c1);
}

// A window frame as the battle's menus draw theirs: the gradient, the border tiles and the drop shadow.
static void MenuWindow(s32 port, s32 x, s32 y, s32 w, s32 h) {
    MenuRect(port, x + 1, y + 1, w - 1, h - 1);
    BattleHud_DrawBoxBorder(x, y, w, h);
    BattleHud_DrawTranslucentShadowRect(x - 2, y - 2, w + 6, h + 6, 0);
}

// While a window opens it first grows from its middle (only its gradient), then its contents come in: drawn first,
// a black veil over them fades out (hippodrome-utils window_anim.h; AGENTS.md design principle 2).
static s32 WindowGrowing(s32 port, s32 x, s32 y, s32 w, s32 h, const hu_window_anim* anim) {
    f32 size = hu_window_anim_size(anim);
    if (hu_window_anim_fill(anim) > 0.0f) {
        return 0;
    }
    {
        s32 w2 = (s32)(w * size), h2 = (s32)(h * size);
        if (w2 >= 2 && h2 >= 2) {
            MenuRect(port, x + (w - w2) / 2, y + (h - h2) / 2, w2, h2);
        }
    }
    return 1;
}

static void WindowVeil(s32 x, s32 y, s32 w, s32 h, const hu_window_anim* anim) {
    f32 fill = hu_window_anim_fill(anim);
    if (fill < 1.0f) {
        BattleHud_DrawTranslucentShadowRect(x, y, w + 1, h + 1, (s32)(0xFF * (1.0f - fill)));
    }
}

// =============================================================================================================
// Mid-battle move description
// =============================================================================================================

static hu_move_desc sDesc[2];
static u32 sDescFrame[2]; // sFrame + 1 of the last frame the side's fight menu read its buttons
static s32 sDescInit;

void PortEnh_MoveMenuInput(struct ActivePokemon* a) {
    static const int8_t slot_of[4] = { 0, 1, 2, 3 }; // up, right, down, left: the C buttons' slots
    s32 s;
    u16 held;
    u8 dirs = 0;
    u8 usable = 0;
    s32 i;

    if (!Port_Enh_MoveDescriptionsEnabled() || !IsHumanSide(a) || a->state.controller == NULL) {
        return;
    }
    s = SideOf(a);
    if (!sDescInit) {
        hu_move_desc_init(&sDesc[0], 5, 3);
        hu_move_desc_init(&sDesc[1], 5, 3);
        sDescInit = 1;
    }
    held = a->state.controller->buttonDown;
    if (held & BTN_DUP) {
        dirs |= HU_DPAD_UP;
    }
    if (held & BTN_DRIGHT) {
        dirs |= HU_DPAD_RIGHT;
    }
    if (held & BTN_DDOWN) {
        dirs |= HU_DPAD_DOWN;
    }
    if (held & BTN_DLEFT) {
        dirs |= HU_DPAD_LEFT;
    }
    for (i = 0; i < 4; i++) {
        if (MoveUsable(a, i)) {
            usable |= 1 << i;
        }
    }
    if (hu_move_desc_update(&sDesc[s], dirs, slot_of, usable)) {
        BattleAnim_PlayMenuScrollSoundEffect();
    }
    sDescFrame[s] = sFrame + 1;
}

#define DESC_LINE 13      // the battle font's (set 1) line pitch
#define DESC_LINES 3       // the window's usual lines under the header (the Pokémon Lab's box); it grows past them
#define DESC_MAX_LINES 6   // the most that is drawn
#define DESC_MIN_W 200     // the menus' width
#define DESC_MAX_W 222     // the room beside the side's own status box, up to the screen's other edge
#define DESC_PAD 6         // from the window's sides to its text
#define DESC_GAP 8         // between the header's fields, when there is room
#define DESC_MIN_GAP 4     // the least there is between them: under it, TYPE has a line of its own
#define DESC_TEXT_BYTES 512 // a description and its terminator

static char** sDetailText;   // textdata 6: TYPE/, POWER/, ACCURACY/ (the Lab's move details)
static char** sTypeText;     // 0x26: the type names
static char** sMoveDescText; // 0xB: the move descriptions

// Fetched again for every description: each battle opens the text archive anew (Text_InitStringTables, in the
// battle's memory) and the last one's tables are freed with it, so tables kept from an earlier battle are stale.
static void LoadTables(void) {
    sDetailText = Text_GetStringTable(6);
    sTypeText = Text_GetStringTable(0x26);
    sMoveDescText = Text_GetStringTable(0xB);
}

// The bytes of the line `text` starts with (up to its line break) that fit in `width`: all of them, or up to the last
// space that fits, or as many characters as fit when there is no space (Japanese). The text is changed while it runs.
static size_t FittingBytes(char* text, s32 width) {
    size_t whole = strcspn(text, "\n");
    size_t fits = 0;
    size_t space = 0;
    const u8* p = (const u8*)text;

    while ((size_t)((const char*)p - text) < whole) {
        size_t len;
        char end;
        s32 w;
        Font_NextCode(&p);
        len = (size_t)((const char*)p - text);
        end = text[len];
        text[len] = '\0';
        w = Font_MeasureTextExtent(1, 0, "%s", text);
        text[len] = end;
        if (w > width) {
            return (space != 0) ? space : (fits != 0) ? fits : len;
        }
        fits = len;
        if (end == ' ') {
            space = len;
        }
    }
    return whole;
}

// Breaks the description into `lines` (pointers into `text`, its copy) and returns how many. The string's own line
// breaks are kept, but a line too wide for the window is broken again, and what is left of it runs on into the next
// line unless a sentence ends there.
static s32 DescriptionLines(s32 move, char text[DESC_TEXT_BYTES], char* lines[DESC_MAX_LINES]) {
    char* d = text;
    s32 n = 0;

    snprintf(text, DESC_TEXT_BYTES, "%s", Text_GetString(NULL, 0, sMoveDescText, move - 1));
    while (*d != '\0' && n < DESC_MAX_LINES) {
        size_t fits = FittingBytes(d, DESC_MAX_W - 2 * DESC_PAD);
        lines[n++] = d;
        d += fits;
        if (*d == '\n') {
            *d++ = '\0';
        } else if (*d == ' ') {
            char* nl = strchr(d, '\n');
            if (nl != NULL && strchr(".!?", nl[-1]) == NULL) {
                *nl = ' ';
            }
            *d++ = '\0';
        } else if (*d != '\0') { // no space to break at: the next line starts with this character
            size_t rest = strlen(d);
            if (d + rest + 1 == text + DESC_TEXT_BYTES) {
                rest--; // the copy is full
            }
            memmove(d + 1, d, rest);
            d[1 + rest] = '\0';
            *d++ = '\0';
        }
    }
    return n;
}

// The header's fields: the Lab's label, then the move's value.
typedef struct DescField {
    const char* label;
    char value[32];
    Color_RGBA8 color; // the value's
    s32 label_w;
    s32 w; // label and value
} DescField;

static void MeasureField(DescField* f, s32 label) {
    const char* end;
    f->label = Text_GetString(NULL, 0, sDetailText, label);
    f->label_w = Font_MeasureTextExtent(1, 0, "%s", f->label);
    end = f->label + strlen(f->label);
    if (end != f->label && end[-1] >= 'A' && end[-1] <= 'Z') {
        f->label_w += 4; // the German ROM's ACCURACY label has no slash
    }
    f->w = f->label_w + Font_MeasureTextExtent(1, 0, "%s", f->value);
}

static void DrawMoveDescription(ActivePokemon* a, s32 s, s32 slot, const hu_window_anim* anim) {
    static const Color_RGBA8 white = { 0xFF, 0xFF, 0xFF, 0xFF };
    s32 move = a->state.runtime.moves[slot];
    s32 port = PortOf(a);
    s32 menu_up = a->state.showingCommandOptions == 1; // R shows the move list
    char text[DESC_TEXT_BYTES];
    char* lines[DESC_MAX_LINES];
    DescField fields[3]; // TYPE/<type>  POWER/<power>  ACCURACY/<accuracy>%
    s32 n, i, w, h, x, y, tx, ty;
    s32 rows; // the header's
    s32 fields_w, room;
    s32 type;
    u8 alpha;

    if (move <= 0 || move > STRUGGLE) {
        return;
    }
    LoadTables();
    n = DescriptionLines(move, text, lines);

    type = PokemonType_ToDisplayIndex(gMoveData[move - 1].type);
    snprintf(fields[0].value, sizeof(fields[0].value), "%s", Text_GetString(NULL, 0, sTypeText, type));
    fields[0].color = gTypeDisplayInfo[type].color;
    if (PortRule_MovePower(move, gMoveData[move - 1].power, NULL) >= 2) {
        snprintf(fields[1].value, sizeof(fields[1].value), "%d", gMoveData[move - 1].power);
    } else {
        snprintf(fields[1].value, sizeof(fields[1].value), "---");
    }
    fields[1].color = white;
    snprintf(fields[2].value, sizeof(fields[2].value), "%d%%",
             (((gMoveData[move - 1].accuracy * 100) / 255) + 2) / 5 * 5);
    fields[2].color = white;
    fields_w = 0;
    for (i = 0; i < 3; i++) {
        MeasureField(&fields[i], 0x12 + i);
        fields_w += fields[i].w;
    }

    rows = 1;
    if (fields_w + 2 * DESC_MIN_GAP + 2 * DESC_PAD > DESC_MAX_W) {
        rows = 2;
        fields_w -= fields[0].w;
    }

    // as wide as the text needs (a translation can be longer than the ROM's), at least the menus' width
    w = fields_w + 2 * DESC_GAP + 2 * DESC_PAD;
    for (i = 0; i < n; i++) {
        s32 lw = Font_MeasureTextExtent(1, 0, "%s", lines[i]) + 2 * DESC_PAD;
        if (lw > w) {
            w = lw;
        }
    }
    if (w < DESC_MIN_W) {
        w = DESC_MIN_W;
    }
    if (w > DESC_MAX_W) {
        w = DESC_MAX_W;
    }
    h = 4 + DESC_LINE * (rows + ((n > DESC_LINES) ? n : DESC_LINES)) + 3;
    // under the side's menu bar (side 0 at the top, side 1 at the bottom), or beside the move list while R shows it
    if (s == 0) {
        x = (w > 220) ? 316 - w : 96;
        y = menu_up ? 15 + 56 + 5 : 15 + 16 + 5;
    } else {
        x = 224 - w; // left of the side's status box, as the menu bar and the move list are
        y = menu_up ? 166 - 5 - h : 206 - 5 - h;
    }
    if (WindowGrowing(port, x, y, w, h, anim)) {
        return;
    }
    MenuWindow(port, x, y, w, h);
    alpha = (u8)(0xFF * hu_window_anim_fill(anim));

    Font_BeginTranslucentTextRendering();
    Font_SetActive(1, 0);
    // one row: the room the fields leave is shared evenly between them, the first at the left, the last at the right
    room = w - 2 * DESC_PAD - fields_w;
    tx = x + DESC_PAD;
    ty = y + 4;
    for (i = 0; i < 3; i++) {
        const DescField* f = &fields[i];
        Gfx_SetEnvColor(0xFF, 0xC8, 0xC8, alpha);
        Font_Printf(tx, ty, "%s", f->label);
        Gfx_SetEnvColor(f->color.r, f->color.g, f->color.b, alpha);
        Font_Printf(tx + f->label_w, ty, "%s", f->value);
        if (rows == 1) {
            tx += f->w + ((i == 0) ? room / 2 : room - room / 2);
        } else if (i == 0) {
            ty += DESC_LINE;
        } else {
            tx += f->w + ((room < 2 * DESC_GAP) ? room : 2 * DESC_GAP);
        }
    }
    ty += DESC_LINE;
    Gfx_SetEnvColor(0xFF, 0xFF, 0xFF, alpha);
    for (i = 0; i < n; i++) {
        Font_Printf(x + DESC_PAD, ty + DESC_LINE * i, "%s", lines[i]);
    }
    Gfx_SetEnvColor(0xFF, 0xFF, 0xFF, 0xFF);
    Font_EndTexturedTextRendering();
}

static void MoveDescriptionFrame(void) {
    s32 s;
    if (!sDescInit) {
        return;
    }
    for (s = 0; s < 2; s++) {
        ActivePokemon* a = sActivePokemon[s];
        s32 slot;
        if (a == NULL) {
            continue;
        }
        if (sDescFrame[s] != sFrame + 1 && sDescFrame[s] != sFrame) {
            // the fight menu did not read its buttons this frame: it is gone, the window closes
            hu_move_desc_close(&sDesc[s]);
        }
        slot = hu_move_desc_shown(&sDesc[s]);
        if (slot < 0 || sBattleScene.scene->mode != 1 || a->state.selectedCommandOption == 3) {
            if (slot >= 0 && a->state.selectedCommandOption == 3) {
                hu_move_desc_reset(&sDesc[s]); // the move is picked: gone at once
            }
            continue;
        }
        if (s == 0) {
            gDPPortAnchorLeft(gDisplayListHead++);
        } else {
            gDPPortAnchorRight(gDisplayListHead++);
        }
        DrawMoveDescription(a, s, slot, &sDesc[s].anim);
        gDPPortAnchorEnd(gDisplayListHead++);
    }
}

// =============================================================================================================
// Order queueing
// =============================================================================================================

static hu_order_queue sQueue[2];
static hu_window_anim sQueueWin[2];
static u8 sQueueShown[2];    // the hu_oq_state the window shows (it keeps showing the last one while it closes)
static u8 sLive[2];          // the side's command menu is up (the order is being entered or the player picks)
static u32 sCommandFrame[2]; // sFrame + 1 of the last frame the battle asked this side for its action
static s32 sQueuedRoster[2]; // the Pokémon (rosterIndex) the order was given for
static u16 sInjected[2];     // buttons pressed for the player this frame (taken back after the command input)
static s32 sQueueInit;
static s32 sCommandSeen; // a command phase has come up in this battle (no queueing during the opening)

// The command phase frame (sElapsedOrderSelectionTime) on which a queued order is picked: the COM picks at frame 10
// once the player has (BattleScene_ApplyCpuChoice: elapsed >= 10 and the player's selectedCommandOption == 3, checked
// in side order), so a pick on frame 9 lets the turn start on frame 10 whichever side the player is on, as when
// mashing.
#define kQueuePickTimer 9.0f

static void QueueInit(void) {
    s32 s;
    for (s = 0; s < 2; s++) {
        // Open on the first frame; PlayerCommandBegin picks on the game's command-phase timer instead.
        hu_oq_init(&sQueue[s], 1, 0xFFFF);
        hu_window_anim_init(&sQueueWin[s], 6, 4);
        sLive[s] = 0;
        sCommandFrame[s] = 0;
        sQueuedRoster[s] = -1;
        sQueueShown[s] = HU_OQ_HIDDEN;
        sInjected[s] = 0;
    }
    sCommandSeen = 0;
    sQueueInit = 1;
}

void PortEnh_BattleMenusBegin(void) {
    QueueInit();
    if (sDescInit) {
        hu_move_desc_reset(&sDesc[0]);
        hu_move_desc_reset(&sDesc[1]);
    }
}

static void QueueLog(s32 s, const char* what, f32 elapsed) {
    if (Port_Enh_Log()) {
        fprintf(stderr, "[order-queue] side %d: %s (state %d slot %d, frame %u, command frame %d)\n", (int)s, what,
                (int)sQueue[s].state, (int)sQueue[s].slot, (unsigned)sFrame, (int)elapsed);
    }
}

static void Drop(s32 s, const char* why) {
    if (sQueue[s].state != HU_OQ_HIDDEN || sQueue[s].entering) {
        QueueLog(s, why, -1.0f);
    }
    hu_oq_cancel(&sQueue[s]);
    sQueuedRoster[s] = -1;
}

// Whether the queued order can still be given (the game's own rules for its command menu:
// BattleScene_CollectPlayerAction). `at_menu`: the side's command menu is coming up now (the lock checks only mean
// something then: during the turn the battle sets and clears those flags while it plays the moves out).
static s32 OrderLegal(ActivePokemon* a, ActivePokemon* foe, s32 s, s32 at_menu) {
    hu_order_queue* q = &sQueue[s];
    const BattleMonRuntime* rt = &a->state.runtime;
    if (IncomingSlot(a) < 0 && (a->state.replacementState == 0x10 || rt->currentHp == 0)) {
        return 0; // fainted, and no replacement picked yet: the next menu is the forced replacement
    }
    if (sQueuedRoster[s] >= 0 && OrderMon(a) != sQueuedRoster[s]) {
        return 0; // a different Pokémon is out (or on its way in) now
    }
    if (at_menu && ((rt->volatileStatusFlags & 0x60) || (rt->immobilizedReason & IMMOBILIZED_ACTION_LOCKED))) {
        return 0; // the second turn of Fly, Dig, Solar Beam..., a rampage or recharging: no menu at all this turn
    }
    if (q->state == HU_OQ_SWITCH_QUEUED) {
        return SwitchLegal(a, q->slot);
    }
    if (q->state == HU_OQ_MOVE_QUEUED) {
        if (at_menu && ((rt->pendingStatusCondition & 0x27) ||
                        (rt->immobilizedReason & (IMMOBILIZED_BIDING | IMMOBILIZED_TRAPPING)) ||
                        (foe->state.runtime.immobilizedReason & IMMOBILIZED_TRAPPING))) {
            return 0; // asleep, frozen, locked into a move or held by a trapping move: Fight picks no move
        }
        return MoveLegal(a, q->slot);
    }
    return 1;
}

void PortEnh_PlayerCommandBegin(struct ActivePokemon* a, struct ActivePokemon* foe, float elapsed) {
    s32 s;
    hu_order_queue* q;
    Controller* c;
    hu_oq_action act;

    if (!Port_Enh_OrderQueueEnabled() || !QueueAllowed(a, foe) || a->state.controller == NULL) {
        return;
    }
    if (!sQueueInit) {
        QueueInit();
    }
    s = SideOf(a);
    q = &sQueue[s];
    c = a->state.controller;
    sCommandFrame[s] = sFrame + 1;
    sCommandSeen = 1;
    sInjected[s] = 0;
    if (a->state.replacementState == 0x10) {
        Drop(s, "fainted: dropped");
        sLive[s] = 1;
        return;
    }
    if (foe->state.replacementState == 0x10) {
        return; // the other side sends in a replacement: this side's menu is not up, the turn is not over yet
    }
    if (!sLive[s]) {
        // the moves have played out and this side's command menu comes up
        sLive[s] = 1;
        if (hu_oq_queued(q) && !OrderLegal(a, foe, s, 1)) {
            Drop(s, "illegal at the command menu: dropped");
        } else {
            if (!hu_oq_queued(q) && q->state != HU_OQ_HIDDEN) {
                QueueLog(s, "not queued at the command menu: dropped", elapsed);
            }
            hu_oq_resolution_end(q);
            if (q->entering) {
                QueueLog(s, "entering", elapsed);
            }
        }
    }
    if (!q->entering) {
        return;
    }
    if (c->buttonPressed & BTN_Z) {
        hu_oq_z(q); // taken back: the player picks as usual
        BattleAnim_PlayMenuBackSoundEffect();
        QueueLog(s, "Z: taken back", elapsed);
        return;
    }
    // not the COM's 30/90 frames (hippodrome-utils' default): the COM picks early once the player has, so that timing
    // made a queued order slower than mashing the buttons
    q->pick_frame = (elapsed >= kQueuePickTimer) ? (u16)(q->frame + 1) : 0xFFFF;
    act = hu_oq_command_frame(q);
    switch (act) {
        case HU_OQ_OPEN_FIGHT:
        case HU_OQ_OPEN_SWITCH:
            if (a->state.selectedCommandOption == 0) {
                sInjected[s] = (act == HU_OQ_OPEN_FIGHT) ? BTN_A : BTN_B;
            } else if (a->state.selectedCommand != (u32)((act == HU_OQ_OPEN_FIGHT) ? 1 : 2)) {
                Drop(s, "the player opened another menu: dropped");
            }
            break;
        case HU_OQ_PICK: {
            s32 slot = q->slot;
            s32 is_switch = a->state.selectedCommand == 2;
            if (a->state.selectedCommandOption == 3) {
                break; // the player picked by themselves
            }
            if (is_switch && a->state.selectedCommandOption == 2 && SwitchLegal(a, slot)) {
                sInjected[s] = (a->sessionTeams->tagTeamMember[0]->numberOfPokemonBrought < 4) ? kSwitch3[slot % 3]
                                                                                                : kSwitch6[slot % 6];
                QueueLog(s, "picked the party member", elapsed);
            } else if (!is_switch && a->state.selectedCommand == 1 && a->state.selectedCommandOption == 1 &&
                       MoveLegal(a, slot)) {
                sInjected[s] = kMoveButton[slot & 3];
                QueueLog(s, "picked the move", elapsed);
            } else {
                QueueLog(s, "the menu could not take it: dropped", elapsed);
            }
            sQueuedRoster[s] = -1;
            break;
        }
        default:
            break;
    }
    if (sInjected[s] != 0) {
        c->buttonPressed |= sInjected[s];
        c->buttonDown |= sInjected[s];
    }
}

void PortEnh_PlayerCommandEnd(struct ActivePokemon* a) {
    s32 s;
    if (!sQueueInit || a == NULL || a->state.controller == NULL) {
        return;
    }
    s = SideOf(a);
    if (sInjected[s] != 0) {
        a->state.controller->buttonPressed &= ~sInjected[s];
        a->state.controller->buttonDown &= ~sInjected[s];
        sInjected[s] = 0;
    }
}

// The queue's buttons while the turn plays out (the side's command menu is not up).
static void QueueInput(ActivePokemon* a, ActivePokemon* foe, s32 s) {
    hu_order_queue* q = &sQueue[s];
    u16 p = a->state.controller->buttonPressed;
    s32 changed = 0, back = 0;
    s32 i;

    if (q->entering) {
        return;
    }
    if (p & BTN_Z) {
        back = q->state != HU_OQ_HIDDEN;
        changed = hu_oq_z(q);
        if (q->state == HU_OQ_HIDDEN) {
            sQueuedRoster[s] = -1;
        }
    } else if (q->state == HU_OQ_SWITCH_SELECT) {
        // the party menu's own buttons: with more than three brought B and A pick party members too
        s32 brought = a->sessionTeams->tagTeamMember[0]->numberOfPokemonBrought;
        s32 three = brought < 4;
        PortEnh_ComboQueueMenu(a, !three);
        for (i = 0; i < (three ? 3 : 6); i++) {
            u16 b = three ? kSwitch3[i] : kSwitch6[i];
            if ((p & b) && SwitchLegal(a, i)) {
                changed = hu_oq_pick(q, i);
                break;
            }
        }
        if (!changed && (p & BTN_L)) {
            back = changed = hu_oq_l(q);
        }
    } else if (q->state == HU_OQ_MOVE_SELECT) {
        PortEnh_ComboQueueMenu(a, 0);
        for (i = 0; i < 4; i++) {
            if ((p & kMoveButton[i]) && MoveLegal(a, i)) {
                changed = hu_oq_pick(q, i);
                break;
            }
        }
        if (!changed && (p & BTN_L)) {
            back = changed = hu_oq_l(q);
        }
    } else if (p & BTN_A) {
        changed = hu_oq_a(q);
    } else if (p & BTN_B) {
        changed = hu_oq_b(q);
    } else if (p & BTN_L) {
        back = changed = hu_oq_l(q);
    }
    if (hu_oq_queued(q)) {
        sQueuedRoster[s] = OrderMon(a);
    }
    if (changed) {
        if (back) {
            BattleAnim_PlayMenuBackSoundEffect();
        } else {
            BattleAnim_PlayMenuConfirmSoundEffect();
        }
        QueueLog(s, "menu", -1.0f);
    }
    if (hu_oq_queued(q) && !OrderLegal(a, foe, s, 0)) {
        Drop(s, "became illegal: dropped");
    }
}

#if defined(VERSION_JP)
#define BATTLE_MESSAGES Text_GetStringTable(0x1E)
#define MOVE_NAMES Text_GetStringTable(0x25)
#else // the battle's own
#define BATTLE_MESSAGES sBattleMessagesTable
#define MOVE_NAMES sMoveNameTable
#endif

// The command menu's A / B half (the game's bar has S にげる too, which the queue does not take).
#define QUEUE_BAR_W 134

static void DrawFightPokemonBar(ActivePokemon* a, s32 x, s32 y, s32 port) {
    MenuWindow(port, x, y, QUEUE_BAR_W, 16);
    gSPDisplayList(gDisplayListHead++, gUiMaskedTextureDL);
    Gfx_DrawTextureRgba16Ia8(x + 7, y + 3, 16, 12, gButtonA, gButtonAMask, 0x10, 0x100000);
    Gfx_DrawTextureRgba16Ia8(x + 70, y + 3, 16, 12, gButtonB, gButtonBMask, 0x10, 0x100000);
    gSPDisplayList(gDisplayListHead++, gUiRestoreTextureDL);
    Font_BeginTranslucentTextRendering();
    Font_SetActive(1, 0);
    Font_Printf(x + 24, y + 3, Text_GetString(NULL, 0, BATTLE_MESSAGES, 0x9E));
    Font_Printf(x + 88, y + 3, Text_GetString(NULL, 0, BATTLE_MESSAGES, 0x9F));
    Font_EndTexturedTextRendering();
}

// The order on a bar: "Next: <move>" or "Next: <Pokémon>", with the buttons that take it back.
static void DrawQueuedBar(ActivePokemon* a, s32 s, s32 x, s32 y, s32 port) {
    hu_order_queue* q = &sQueue[s];
    char line[96];
    const char* what = "";
    const char* hint = Port_TextPortString("PORT_QUEUE_HINT");

    MenuWindow(port, x, y, 200, 16);
    if (q->state == HU_OQ_MOVE_QUEUED || sQueueShown[s] == HU_OQ_MOVE_QUEUED) {
        u8 moves[4], pp[4], disabled;
        s32 m;
        OrderMoves(a, moves, pp, &disabled);
        m = (q->slot >= 0) ? moves[q->slot & 3] : 0;
        what = (m > 0 && m <= STRUGGLE) ? Text_GetString(NULL, 0, MOVE_NAMES, m - 1) : "";
    } else {
        TeamRoster* team = a->sessionTeams->tagTeamMember[0];
        if (q->slot >= 0 && q->slot < 6) {
            what = (const char*)team->pokemonPicked[q->slot].nickname;
        }
    }
    snprintf(line, sizeof line, "%s %s", Port_TextPortString("PORT_QUEUE_NEXT"), what);
    Font_BeginTranslucentTextRendering();
    Font_SetActive(1, 0);
    Font_Printf(x + 6, y + 3, line);
    Gfx_SetEnvColor(0xE0, 0xE0, 0xF0, 0xFF);
    Font_Printf(x + 200 - 6 - Font_MeasureTextExtent(1, 0, hint), y + 3, hint);
    Gfx_SetEnvColor(0xFF, 0xFF, 0xFF, 0xFF);
    Font_EndTexturedTextRendering();
}

// The fight menu's move list for the order's Pokémon. While a replacement is on its way in, the side's ActivePokemon
// still holds the fainted Pokémon, so the list is drawn from a copy that holds the replacement's moves and PP.
static void DrawMoveList(ActivePokemon* a, s32 x, s32 y, s32 port) {
    static ActivePokemon sIncoming;
    s32 in = IncomingSlot(a);
    s32 i;
    if (in < 0) {
        BattleHud_DrawMoveSelectMenu(a, x, y, port);
        return;
    }
    sIncoming = *a;
    sIncoming.state.rosterIndex = in;
    sIncoming.state.runtime.uniqueStatusFlags &= ~8; // (Transform's and Mimic's moves were the fainted Pokémon's)
    OrderMoves(a, sIncoming.state.runtime.moves, sIncoming.state.runtime.pp, &sIncoming.state.runtime.disabledMoveState);
    for (i = 0; i < 4; i++) {
        sIncoming.state.moveSlotIllegality[i] = 0;
    }
    BattleHud_DrawMoveSelectMenu(&sIncoming, x, y, port);
}

static void DrawQueue(ActivePokemon* a, s32 s) {
    const hu_window_anim* w = &sQueueWin[s];
    // Widescreen: at the top, level with the compact status boxes and in the gap between them. At 4:3 the gap is too
    // narrow for the game's 200-wide panels, so the window goes under the side's status box (side 0 top left, side 1
    // bottom right, as their menus).
    s32 top = Port_WideMarginN64() >= 40;
    s32 three = a->sessionTeams->tagTeamMember[0]->numberOfPokemonBrought < 4;
    s32 x = (s == 0) ? 96 : 25, y = top ? 16 : ((s == 0) ? 60 : 120);
    s32 W, H;
    s32 port = PortOf(a);
    u8 shown = sQueueShown[s];

    switch (shown) {
        case HU_OQ_SHOWING:
            W = QUEUE_BAR_W;
            H = 16;
            break;
        case HU_OQ_MOVE_SELECT:
            W = 199;
            H = 56;
            break;
        case HU_OQ_SWITCH_SELECT:
            W = three ? 99 : 200;
            H = 102;
            break;
        default:
            W = 200;
            H = 16;
            break;
    }
    if (s != 0 && !top) {
        y = 196 - H;
    }
    if (WindowGrowing(port, x, y, W, H, w)) {
        return;
    }
    switch (shown) {
        case HU_OQ_SHOWING:
            DrawFightPokemonBar(a, x, y, port);
            break;
        case HU_OQ_MOVE_SELECT:
            DrawMoveList(a, x, y, port);
            break;
        case HU_OQ_SWITCH_SELECT:
            if (three) {
                BattleHud_DrawTeamStatusList(a, a->sessionTeams->tagTeamMember[0], x, y, port);
            } else {
                BattleHud_DrawDoublesTeamStatusList(a, x, y, port);
            }
            break;
        default:
            DrawQueuedBar(a, s, x, y, port);
            break;
    }
    WindowVeil(x, y, W, H, w);
    // a tab above the window says what it is for
    {
        const char* title = Port_TextPortString("PORT_QUEUE_TITLE");
        s32 tw = Font_MeasureTextExtent(1, 0, title);
        static Color_RGB8 kTab = { 0x10, 0x10, 0x18 };
        Battle_DrawGradientRectWrapper(x + 4, y - 14, tw + 8, 13, &kTab, &kTab);
        Font_BeginTranslucentTextRendering();
        Font_SetActive(1, 0);
        Gfx_SetEnvColor(0xFF, 0xFF, 0xFF, (u8)(0xFF * hu_window_anim_fill(w)));
        Font_Printf(x + 8, y - 14, title);
        Gfx_SetEnvColor(0xFF, 0xFF, 0xFF, 0xFF);
        Font_EndTexturedTextRendering();
    }
}

static void OrderQueueFrame(void) {
    s32 s;
    if (!sQueueInit) {
        QueueInit();
    }
    for (s = 0; s < 2; s++) {
        ActivePokemon* a = sActivePokemon[s];
        ActivePokemon* foe = sActivePokemon[!s];
        hu_order_queue* q = &sQueue[s];
        s32 resolving;
        if (a == NULL || foe == NULL || !QueueAllowed(a, foe) || a->state.controller == NULL) {
            continue;
        }
        if (sCommandFrame[s] != sFrame + 1 && sCommandFrame[s] != sFrame) {
            if (sLive[s] && q->entering) {
                Drop(s, "the command menu went before the order was entered: dropped");
            }
            sLive[s] = 0; // the side is not being asked for its action: the turn plays out
        }
        // Open from the frame after the side's order is locked in until its next command menu takes input (the
        // turn-start camera shots and the iris before the menu included, as Diaulos does)
        resolving = sCommandSeen && !sLive[s] && sBattleScene.scene->winner == 0;
        if (resolving) {
            QueueInput(a, foe, s);
        } else if (!sLive[s] && q->state != HU_OQ_HIDDEN && !q->entering && sBattleScene.scene->winner != 0) {
            Drop(s, "the battle is over: dropped");
        }
        if (hu_oq_visible(q) && resolving) {
            sQueueShown[s] = q->state;
            hu_window_anim_set(&sQueueWin[s], 1);
        } else {
            hu_window_anim_set(&sQueueWin[s], 0);
        }
        hu_window_anim_tick(&sQueueWin[s]);
        if (hu_window_anim_visible(&sQueueWin[s])) {
            if (s == 0) {
                gDPPortAnchorLeft(gDisplayListHead++);
            } else {
                gDPPortAnchorRight(gDisplayListHead++);
            }
            DrawQueue(a, s);
            gDPPortAnchorEnd(gDisplayListHead++);
        }
    }
}

// =============================================================================================================

void PortEnh_BattleMenusFrame(void) {
    sFrame++;
    PortEnh_ComboBattleFrame();
    if (Port_Enh_OrderQueueEnabled()) {
        OrderQueueFrame();
    }
}

// Drawn last, over the Pokémon's portraits: the window can reach the other side's.
void PortEnh_BattleOverPortraits(void) {
    if (Port_Enh_MoveDescriptionsEnabled()) {
        MoveDescriptionFrame();
    }
}
