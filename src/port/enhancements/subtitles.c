// Subtitles for the announcer (hippodrome-utils docs/specs/SUBTITLES.md): while a voice line plays, and for 45 frames
// after it ends, its text in the player's language is drawn in a translucent box above the battle message box.
//
// The line comes from src/port/announcer.cpp (Port_AnnouncerClip publishes each line the announcer starts on stream
// channel 1; Port_SubtitleText is its text, or NULL when the setting hides it). The timing and the wrapping are
// hippodrome-utils' (hippodrome/subtitles.h); this side measures the glyphs and draws the box at the end of the frame
// (StageLoader_SetupFrame), with the game's own font: the screen's loaded font set closest to 12 pixels high, the
// characters it lacks from Unifont or Pop (wide codes, as for all translated text).
#include "global.h"
#include "variables.h"
#include "src/graphics_textures.h"
#include "src/stage_loader.h"
#include "src/audio_stream.h"

#include "StadionPort.h"

#include <hippodrome/subtitles.h>

// 320x240 coordinates, doubled on a 640x480 stage. The box sits just above Stadium 1's battle message box (x 50-270,
// from y 180), left-aligned with it and narrower, so it stays clear of the portrait in the command screen's corner.
#define SUBTITLE_BOX_X 50
#define SUBTITLE_BOX_W 204
#define SUBTITLE_BOX_BOTTOM 176
#define SUBTITLE_PAD 6
#define SUBTITLE_MAX_LINES 6
#define SUBTITLE_MAX_CODES HU_SUBTITLE_MAX_CHARS

static hu_subtitle_timer sTimer; // zeroed: the announcer's serial starts at 0

static s32 sCodes[SUBTITLE_MAX_CODES];
static u32 sCodePoints[SUBTITLE_MAX_CODES];
static hu_subtitle_line sLines[SUBTITLE_MAX_LINES];

// The loaded font set to draw with: 12 pixels high if the screen has it, else the nearest (smaller first), or -1.
static s32 Subtitles_PickFontSet(void) {
    static const s32 kOrder[] = { 1, 0, 2, 3, 4, 5 }; // heights 12, 10, 16, 20, 24, 32
    s32 i;

    if (gFontContext == NULL) {
        return -1;
    }
    for (i = 0; i < ARRAY_COUNT(kOrder); i++) {
        FontSet* set = &gFontContext->unk_00[kOrder[i]];
        if (set->texture != NULL && set->height > 0) {
            return kOrder[i];
        }
    }
    return -1;
}

static u32 Subtitles_CodePoint(s32 code) {
    if (code & FONT_WIDE_CODE) {
        return Port_TextWideCodePoint(code & 0xFFFF);
    }
    return (u32)(code & 0xFF); // the ROM font's bytes are ASCII and Latin-1
}

// The western font draws its glyphs this much closer than their widths; the Japanese one is a fixed grid
#define SUBTITLE_TIGHTEN(setIndex) JP_INTL(0, ((setIndex) >= 2) ? 2 : 1)

typedef struct SubtitleFont {
    FontSet* set;
    s32 setIndex;
} SubtitleFont;

// hu_subtitle_wrap's widths: code `index`'s advance in the ROM font (or its wide glyph's), as Subtitles_DrawCode moves
static int Subtitles_Advance(int index, uint32_t cp, void* user) {
    const SubtitleFont* font = (const SubtitleFont*)user;

    return Font_CodeAdvance(font->set, font->setIndex, sCodes[index]) - SUBTITLE_TIGHTEN(font->setIndex);
}

// `text` (the game's encoding) broken into lines no wider than maxWidth (hippodrome/subtitles.h): the number of lines
// (at most SUBTITLE_MAX_LINES; the rest are dropped).
static s32 Subtitles_Wrap(const char* text, FontSet* set, s32 setIndex, s32 maxWidth) {
    const u8* p = (const u8*)text;
    SubtitleFont font = { set, setIndex };
    s32 count = 0;
    s32 code;

    while ((code = Font_NextCode(&p)) != 0 && count < SUBTITLE_MAX_CODES) {
        sCodePoints[count] = Subtitles_CodePoint(code);
        sCodes[count++] = code;
    }
    return hu_subtitle_wrap(sCodePoints, count, maxWidth, Subtitles_Advance, &font, sLines, SUBTITLE_MAX_LINES);
}

// One glyph at x, y, `scale` times its size: the ROM font's, or a wide code's from Unifont/Pop.
static s32 Subtitles_DrawCode(FontSet* set, s32 setIndex, s32 x, s32 y, s32 code, s32 scale) {
    const u8* tex;
    s32 texWidth;
    s32 drawWidth;
    s32 height;
    s32 advance;

    if (code & FONT_WIDE_CODE) {
        PortTextGlyph glyph;

        if (!Port_TextGlyph(code & 0xFFFF, set->height, &glyph)) {
            return x;
        }
        tex = glyph.tex;
        texWidth = glyph.tex_width;
        drawWidth = glyph.draw_width;
        height = glyph.height;
        advance = glyph.advance;
    } else {
        tex = set->texture + Font_MapGlyphCode(JP_INTL(code, code & 0xFF)) * set->width * set->height;
        texWidth = set->width;
        advance = Font_CodeAdvance(set, setIndex, code);
        drawWidth = advance;
        height = set->height;
    }
    if (tex != gFontContext->unk_4C) {
        gFontContext->unk_4C = (u8*)tex;
        gDPLoadTextureBlock(gDisplayListHead++, (uintptr_t)tex, G_IM_FMT_IA, G_IM_SIZ_8b, texWidth, height, 0,
                            G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK,
                            G_TX_NOLOD, G_TX_NOLOD);
    }
    Gfx_DrawTexturedRectClipped(x, y, drawWidth * scale, height * scale, 0, 0, 0x400 / scale, 0x400 / scale, 0);
    return x + (advance - SUBTITLE_TIGHTEN(setIndex)) * scale;
}

void Port_SubtitlesDraw(void) {
    const char* text;
    s32 setIndex;
    FontSet* set;
    s32 scale;
    s32 lines;
    s32 lineHeight;
    s32 boxHeight;
    s32 boxY;
    s32 i;
    s32 j;
    // the font state the screen set up and prints with every frame
    u8 savedSet, savedLineHeight, savedFlags;
    s8 savedSpacing;

    // the timing runs whatever the setting, so turning subtitles off mid-line keeps it in step
    if (Port_SubtitleTestActive()) {
        hu_subtitle_timer_pin(&sTimer, 0);
    } else {
        hu_subtitle_timer_tick(&sTimer, (u32)Port_SubtitleSerial(), 0, AudioStream_IsPlaying(1));
    }
    if (!sTimer.active || (text = Port_SubtitleText()) == NULL || *text == '\0') {
        return;
    }
    setIndex = Subtitles_PickFontSet();
    if (setIndex < 0) {
        return;
    }
    set = &gFontContext->unk_00[setIndex];
    scale = StageContext_IsHighResolution() ? 2 : 1;

    lines = Subtitles_Wrap(text, set, setIndex, SUBTITLE_BOX_W - 2 * SUBTITLE_PAD);
    if (lines == 0) {
        return;
    }
    lineHeight = set->height + 1;
    boxHeight = lines * lineHeight + SUBTITLE_PAD + 2;
    boxY = SUBTITLE_BOX_BOTTOM - boxHeight;

    savedSet = gFontContext->setIndex;
    savedSpacing = gFontContext->letterSpacing;
    savedLineHeight = gFontContext->lineHeight;
    savedFlags = gFontContext->flags;

    Gfx_FillRectWithDisplayState(SUBTITLE_BOX_X * scale, boxY * scale, SUBTITLE_BOX_W * scale, boxHeight * scale, 0, 0,
                                 0, 0xA0);
    Font_BeginTranslucentTextRendering();
    Gfx_SetEnvColor(0xFF, 0xFF, 0xFF, 0xFF);
    for (i = 0; i < lines; i++) {
        s32 x = SUBTITLE_BOX_X + SUBTITLE_PAD;
        s32 y = boxY + SUBTITLE_PAD / 2 + 1 + i * lineHeight;

        x *= scale;
        for (j = sLines[i].start; j < sLines[i].end; j++) {
            x = Subtitles_DrawCode(set, setIndex, x, y * scale, sCodes[j], scale);
        }
    }
    Font_EndTexturedTextRendering();

    gFontContext->setIndex = savedSet;
    gFontContext->letterSpacing = savedSpacing;
    gFontContext->lineHeight = savedLineHeight;
    gFontContext->flags = savedFlags;
    gFontContext->unk_4C = NULL; // the glyph the screen last loaded is no longer in texture memory
}
