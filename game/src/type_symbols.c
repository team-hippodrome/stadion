/* PORT: not part of the decomp. The pictures with a type's or a status's name on them, where the ROM's do not do.
 *
 * The battle's move list labels each move with its type as a 32x9 picture ("Normal"), the Pokemon cards and the Lab
 * show it as a 20x20 tile of one or two letters ("N"), and the switch menu stamps a statused Pokemon with a 20x9 picture
 * ("Pz"; 24x11 in the Japanese ROM). They are in the ROM's language, so:
 *   - In Korean and Portuguese, which no ROM has, language-neutral symbols are drawn over the same rectangles, at twice
 *     the size so that they stay sharp (tools/type_icons; src/port/generated/type_symbols.h and status_symbols.h).
 *   - The Dark type (a battle rule can make Bite Dark), which no Stadium 1 ROM has, gets its label and tile from
 *     type_symbols.h too, in the ROM's language like the pictures beside it.
 */
#include "global.h"
#include "types.h"
#include "gfx_rect.h"
#include "graphics_textures.h"
#include "status_icons.h"
#include "type_symbols.h"
#include "ui_graphics.h"
#include "StadionPort.h"

#include "generated/status_symbols.h"
#include "generated/type_symbols.h"

#define TYPE_LABEL_WIDTH 32
#define TYPE_LABEL_HEIGHT 9
#define TYPE_TILE_ORIGINAL_SIZE 20

// The ROM's language as an index of sDarkLabels and sDarkTiles (DARK_LANGUAGES in tools/type_icons/make_type_symbols.py)
static s32 TypeSymbols_RomLanguage(void) {
#if defined(VERSION_JP)
    return 5;
#else
    if (PORT_VERSION_ES) {
        return 1;
    }
    if (PORT_VERSION_IT) {
        return 2;
    }
    if (PORT_VERSION_FR) {
        return 3;
    }
    if (PORT_VERSION_DE) {
        return 4;
    }
    return 0;
#endif
}

// The reverse of PokemonType_ToDisplayIndex()
static s32 TypeSymbols_TypeOfIndex(s32 type_index) {
    if (type_index >= PORT_TYPE_INDEX_STEEL) {
        return (type_index == PORT_TYPE_INDEX_STEEL) ? STEEL : FAIRY;
    }
    return (type_index >= 9) ? type_index + 0xB : type_index;
}

// Draws a picture of tw x th texels over the w x h rectangle at (x, y).
static void TypeSymbols_DrawScaled(s32 x, s32 y, s32 w, s32 h, const u8* picture, s32 tw, s32 th) {
    gDPLoadTextureBlock(gDisplayListHead++, picture, G_IM_FMT_RGBA, G_IM_SIZ_16b, tw, th, 0,
                        G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD,
                        G_TX_NOLOD);
    Gfx_DrawTexturedRectClipped(x, y, w, h, 0, 0, (tw << 10) / w, (th << 10) / h, 0);
}

void TypeSymbols_DrawLabel(s32 x, s32 y, s32 type, u8* original) {
    if (Port_TextNeedsSymbols() && type >= 0 && type < TYPE_SYMBOL_COUNT && sTypeSymbols[type] != NULL) {
        TypeSymbols_DrawScaled(x, y, TYPE_LABEL_WIDTH, TYPE_LABEL_HEIGHT, sTypeSymbols[type], TYPE_SYMBOL_WIDTH,
                               TYPE_SYMBOL_HEIGHT);
        return;
    }
    if (type == DARK) {
        original = (u8*)sDarkLabels[TypeSymbols_RomLanguage()];
    }
    Gfx_DrawTextureRgba16(x, y, TYPE_LABEL_WIDTH, TYPE_LABEL_HEIGHT, original, TYPE_LABEL_WIDTH, 0);
}

s32 TypeSymbols_DrawOwnTile(s32 x, s32 y, s32 type_index) {
    s32 type = TypeSymbols_TypeOfIndex(type_index);
    const u8* picture = NULL;
    s32 size = TYPE_TILE_SIZE;

    if (Port_TextNeedsSymbols() && type >= 0 && type < TYPE_SYMBOL_COUNT) {
        picture = sTypeTileSymbols[type];
    }
    if (picture == NULL && type == DARK) {
        picture = sDarkTiles[TypeSymbols_RomLanguage()];
        size = TYPE_TILE_ORIGINAL_SIZE;
    }
    if (picture == NULL) {
        return FALSE;
    }
    TypeSymbols_DrawScaled(x, y, TYPE_TILE_ORIGINAL_SIZE, TYPE_TILE_ORIGINAL_SIZE, picture, size, size);
    return TRUE;
}

void TypeSymbols_DrawTile(s32 x, s32 y, s32 type_index, u8* original) {
    if (!TypeSymbols_DrawOwnTile(x, y, type_index)) {
        Gfx_DrawTextureRgba16(x, y, TYPE_TILE_ORIGINAL_SIZE, TYPE_TILE_ORIGINAL_SIZE, original,
                              TYPE_TILE_ORIGINAL_SIZE, 0);
    }
}

void TypeSymbols_DrawStatus(s32 x, s32 y, s32 w, s32 h, s32 status, u8* original) {
    if (Port_TextNeedsSymbols() && status > 0 && status < STATUS_SYMBOL_COUNT) {
        TypeSymbols_DrawScaled(x, y, w, h, sStatusSymbols[status], STATUS_SYMBOL_WIDTH, STATUS_SYMBOL_HEIGHT);
        return;
    }
    Gfx_DrawTextureRgba16(x, y, w, h, original, w, 0);
}
