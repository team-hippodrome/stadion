#ifndef TYPE_SYMBOLS_H
#define TYPE_SYMBOLS_H

#include "ultra64.h"

/* PORT: not part of the decomp. The pictures with a type's or a status's name on them (type_symbols.c). `original` is
 * the ROM's picture, drawn unless the text language or the Dark type needs another. */

// PokemonType_ToDisplayIndex() of DARK, which follows Dragon in the tables by display index (names, colours, tiles)
#define PORT_TYPE_INDEX_DARK 16
// STEEL and FAIRY, which only species have, follow it
#define PORT_TYPE_INDEX_STEEL 17
#define PORT_TYPE_INDEX_FAIRY 18

// The battle's move list: a 32x9 label. type: a type id (gMoveData[].type)
void TypeSymbols_DrawLabel(s32 x, s32 y, s32 type, u8* original);
// The Pokemon cards: a 20x20 tile. type_index: PokemonType_ToDisplayIndex() of the type (gMoveDisplayInfo[].type)
void TypeSymbols_DrawTile(s32 x, s32 y, s32 type_index, u8* original);
// The same for code that draws in copy mode (gUiEnvTintTextureDL goes first): draws nothing and returns FALSE when the
// ROM's tile is the one to draw
s32 TypeSymbols_DrawOwnTile(s32 x, s32 y, s32 type_index);
// The battle's switch menu: a w x h stamp. status: Status_ToDisplayIconIndex(), or 1 for fainted
void TypeSymbols_DrawStatus(s32 x, s32 y, s32 w, s32 h, s32 status, u8* original);

#endif
