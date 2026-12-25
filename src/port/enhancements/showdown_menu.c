// The Showdown Replays screen (the main menu's Replays button) and the battle it starts. Compiled with the game code.
//
// The screen lists the replays in the `replays` folder, newest first (showdown_files.cpp), in the look of the options
// screen: up and down choose one, left and right turn the page, A plays it and B goes back to the main menu. A replay
// dropped onto the window while the list is up joins it right away.
#include <stdio.h>
#include <stdlib.h>

#include "global.h"
#include "src/audio_sfx.h"
#include "src/audio_channel.h"
#include "src/DDC0.h"
#include "src/controller.h"
#include "src/game_state.h"
#include "src/gfx_buffer.h"
#include "src/graphics_textures.h"
#include "src/hal_libc.h"
#include "src/jpeg_stream.h"
#include "src/memory.h"
#include "src/pokemon_stats.h"
#include "src/session.h"
#include "src/stage_loader.h"
#include "src/text_system.h"
#include "src/ui_graphics.h"
#include "StadionPort.h"
#include "showdown_replay.h"

// One side's trainer and party: every Pokémon the log showed, with the most DVs and Stat Exp can give and 3 PP Ups,
// Showdown's Gen 1 defaults. Both are players, so that the orders come from the log (PortReplay_CollectAction).
static void Replay_BuildSide(s32 side, const SdBattle* battle) {
    TeamRoster* trainer = Trainer_Create(side, 0, (char*)battle->trainer[side], Text_GetPlayerLabel(side + 1));
    s32 slot;
    s32 i;

    for (slot = 0; slot < battle->teamSize[side]; slot++) {
        const SdMon* from = &battle->team[side][slot];
        BattleMon mon;

        bzero(&mon, sizeof(mon));
        Pokemon_CreateDefault(&mon, from->species, from->level);
        mon.otId = battle->trainerId[side]; // OT ID, which the colours come from (hue_picker.c)
        mon.hpStatExp = mon.attackStatExp = mon.defenseStatExp = mon.speedStatExp = mon.specialStatExp = 0xFFFF; // Stat Exp (the DVs are all 15 already)
        for (i = 0; i < 4; i++) {
            mon.moves[i] = from->moves[i];
            mon.pp[i] = 3 << 6;
        }
        Pokemon_PrepareBattleMon(&mon);
        if (from->nickname[0] != '\0') {
            bzero(mon.nickname, sizeof(mon.nickname));
            HAL_Strcpy(mon.nickname, (char*)from->nickname);
        }
        Trainer_AddPokemon(trainer, &mon);
    }
    Team_AddTrainer(side, trainer);
}

static void Replay_Play(const SdBattle* battle) {
    main_pool_push_state('QUIK');

    Session_SetMode(SESSION_MODE_BATTLE_NOW, RULE_CATEGORY_PRIME_CUP, 0); // as Battle Now!
    Replay_BuildSide(0, battle);
    Replay_BuildSide(1, battle);
    PortReplay_Begin(battle);

    main_pool_push_state('FIGT');
    FRAGMENT_LOAD(FRAGMENT_PARTICLE_MATH);
    FRAGMENT_LOAD_AND_CALL(FRAGMENT_BATTLE_ENGINE, 0, &gSessionContext);
    main_pool_pop_state('FIGT');

    PortReplay_End();
    main_pool_pop_state('QUIK');
}

// ---- the list --------------------------------------------------------------------------------------------------------

#define LIST_X 56
#define LIST_Y 92
#define LIST_WIDTH 528
#define LIST_ROWS 9
#define ROW_HEIGHT 32
#define FOOTER_Y 398

static s32 sSelected; // kept while a replay plays, so that the list comes back to it

// Options_DrawBackground in blue
static void List_DrawBackground(void) {
    gDPPipeSync(gDisplayListHead++);

    gDPSetCycleType(gDisplayListHead++, G_CYC_1CYCLE);
    gDPSetTexturePersp(gDisplayListHead++, G_TP_NONE);
    gDPSetCombineLERP(gDisplayListHead++, ENVIRONMENT, PRIMITIVE, TEXEL0, PRIMITIVE, TEXEL0, 0, ENVIRONMENT, 0,
                      ENVIRONMENT, PRIMITIVE, TEXEL0, PRIMITIVE, TEXEL0, 0, ENVIRONMENT, 0);
    gDPSetRenderMode(gDisplayListHead++, G_RM_OPA_SURF, G_RM_OPA_SURF2);
    gDPSetEnvColor(gDisplayListHead++, 0x3C, 0x78, 0xBE, 0xFF);
    gDPSetPrimColor(gDisplayListHead++, 0, 0, 0x1E, 0x46, 0x82, 0xFF);
    gSPClearGeometryMode(gDisplayListHead++, G_ZBUFFER | G_LIGHTING);

    gDPLoadTextureBlock_4b(gDisplayListHead++, PORT_SEGSYM(D_300F780), G_IM_FMT_I, 128, 64, 0, G_TX_NOMIRROR | G_TX_WRAP,
                           G_TX_NOMIRROR | G_TX_WRAP, 7, 6, G_TX_NOLOD, G_TX_NOLOD);

    Gfx_DrawTexturedRectClipped(0, 0, 640, 480, 0, 0, 0x400, 0x400, 0);

    gSPDisplayList(gDisplayListHead++, gUiRestoreTextureDL);
}

static void List_DrawPanel(s32 y, s32 height, u8 red, u8 green, u8 blue) {
    Ui_DrawBorderedPanelNoFill(LIST_X, y, LIST_WIDTH, height);
    gSPDisplayList(gDisplayListHead++, gUiTranslucentFillDL);
    Gfx_FillRectRgba(LIST_X + 7, y + 7, LIST_WIDTH - 14, height - 14, red, green, blue, 0xFF);
    gSPDisplayList(gDisplayListHead++, gUiRestoreTextureDL);
}

// `text` in the largest size that fits, from `size` down
static void List_Print(s32 x, s32 y, s32 width, s32 size, s32 centered, const char* text) {
    static const s32 kRaise[] = { 0, 2, 4 };
    s32 step = 0;
    s32 extent;

    while ((extent = Font_MeasureTextExtent(size, 0, "%s", text)) > width && size > 4) {
        size >>= 1;
        step++;
    }
    Font_SetActive(size, 0);
    Font_Printf(centered ? x + (width - extent) / 2 : x, y + kRaise[step], "%s", text);
}

static void List_DrawRow(s32 index, s32 y, s32 selected) {
    const SdBattle* battle = Port_ShowdownReplays_Get(index);
    char turns[48];

    if (battle == NULL) {
        return;
    }
    snprintf(turns, sizeof(turns), "%d %s", battle->turnCount, Port_TextPortString("PORT_REPLAYS_TURNS"));
    Gfx_SetEnvColor(0xFF, 0xFF, selected ? 0 : 0xFF, 0xFF);
    List_Print(LIST_X + 46, y, 144, 0x10, 0, battle->trainer[0]);
    List_Print(LIST_X + 190, y, 40, 8, 1, "VS");
    List_Print(LIST_X + 236, y, 150, 0x10, 0, battle->trainer[1]);
    List_Print(LIST_X + 380, y + 2, 56, 8, 0, Port_ShowdownReplays_Format(index));
    List_Print(LIST_X + 438, y + 2, 78, 8, 1, turns);
}

static void List_DrawFrame(s32 count) {
    s32 top = sSelected / LIST_ROWS * LIST_ROWS;
    s32 shown = count - top < LIST_ROWS ? count - top : LIST_ROWS;
    s32 i;

    BgStage_DrawFrame();
    List_DrawBackground();
    List_DrawPanel(36, 48, 0x3C, 0x3C, 0xA0);
    List_DrawPanel(LIST_Y, LIST_ROWS * ROW_HEIGHT + 14, 0x1E, 0x1E, 0x64);
    if (count > 0) {
        List_DrawPanel(FOOTER_Y, 46, 0x3C, 0x3C, 0xA0);
        Ui_DrawAnimatedTextureMarker(LIST_X + 14, LIST_Y + 15 + (sSelected - top) * ROW_HEIGHT);
    }

    Font_BeginTranslucentTextRendering();
    Gfx_SetEnvColor(0xFF, 0xFF, 0xFF, 0xFF);
    List_Print(LIST_X + 16, 50, LIST_WIDTH - 32, 0x10, 1, Port_TextPortString("PORT_REPLAYS_TITLE"));
    for (i = 0; i < shown; i++) {
        List_DrawRow(top + i, LIST_Y + 13 + i * ROW_HEIGHT, top + i == sSelected);
    }
    Gfx_SetEnvColor(0xFF, 0xFF, 0xFF, 0xFF);
    if (count == 0) {
        Font_SetActive(0x10, 0);
        Font_SetLineHeight(0x1C);
#if defined(__ANDROID__)
        Font_Printf(LIST_X + 24, LIST_Y + 24, "%s", Port_TextPortString("PORT_REPLAYS_EMPTY_FOLDER"));
#else
        Font_Printf(LIST_X + 24, LIST_Y + 24, "%s", Port_TextPortString("PORT_REPLAYS_EMPTY"));
#endif
    } else {
        List_Print(LIST_X + 20, FOOTER_Y + 13, LIST_WIDTH - 110, 8, 0, Port_TextPortString("PORT_REPLAYS_HINT"));
        if (count > LIST_ROWS) {
            char page[16];

            snprintf(page, sizeof(page), "%d/%d", top / LIST_ROWS + 1, (count + LIST_ROWS - 1) / LIST_ROWS);
            List_Print(LIST_X + LIST_WIDTH - 84, FOOTER_Y + 13, 68, 8, 1, page);
        }
    }
    Font_EndTexturedTextRendering();

    BgStage_AdvanceFrame();
}

static void List_Move(s32 count, s32 to) {
    to = to < 0 ? 0 : to >= count ? count - 1 : to;
    if (count > 0 && to != sSelected) {
        sSelected = to;
        Audio_PlaySoundEffectById(SFX_MENU_SCROLL);
    }
}

// The replay the player picked, or NULL: back to the main menu
static const SdBattle* List_Run(void) {
    const SdBattle* picked = NULL;
    StageContext* stage;
    s32 count = Port_ShowdownReplays_List();
    s32 done = 0;

    sSelected = CLAMP(sSelected, 0, count > 0 ? count - 1 : 0);

    main_pool_push_state('RPLY');
    Gfx_InitDisplayListBuffers(0x10000, 0);
    stage = StageContext_Allocate(1, 0, 2, 0, 2, 1);
    Font_Init(0x1C, 0);
    ASSET_LOAD(D_1000000, common_menu1_ui, 0);
    ASSET_LOAD(D_3000000, menu_select_ui, 0);
    ASSET_LOAD(D_2000000, common_menu2_ui, 0);
    Text_InitStringTables();
    Audio_PlayMusicIfChanged(0x28); // the main menu's
    StageContext_Activate(stage);

    StageFade_StartFromOpaque(8);
    while (StageContext_GetFadeMode() != 0) {
        Controller_PollInputs();
        List_DrawFrame(count);
    }

    while (!done) {
        Controller_PollInputs();
        if (Port_ShowdownReplays_Changed()) {
            count = Port_ShowdownReplays_List();
            sSelected = 0; // the one just added
        }
        if (BTN_IS_PRESSED(gPlayer1Controller, BTN_DUP)) {
            List_Move(count, sSelected > 0 ? sSelected - 1 : count - 1);
        } else if (BTN_IS_PRESSED(gPlayer1Controller, BTN_DDOWN)) {
            List_Move(count, sSelected + 1 < count ? sSelected + 1 : 0);
        } else if (BTN_IS_PRESSED(gPlayer1Controller, BTN_DLEFT)) {
            List_Move(count, sSelected - LIST_ROWS);
        } else if (BTN_IS_PRESSED(gPlayer1Controller, BTN_DRIGHT)) {
            List_Move(count, sSelected + LIST_ROWS);
        } else if (BTN_IS_PRESSED(gPlayer1Controller, BTN_A) && count > 0) {
            picked = Port_ShowdownReplays_Open(sSelected);
            Audio_PlaySoundEffectById(SFX_MENU_CONFIRM);
            done = 1;
        } else if (BTN_IS_PRESSED(gPlayer1Controller, BTN_B)) {
            Audio_PlaySoundEffectById(SFX_MENU_BACK);
            done = 1;
        }
        List_DrawFrame(count);
    }

    if (picked != NULL) {
        Audio_StopMusic(0x10);
    }
    StageContext_SetClearColor(0xFFFF);
    StageFade_StartFromTransparent(8);
    while (StageContext_GetFadeMode() != 1) {
        Controller_PollInputs();
        List_DrawFrame(count);
    }
    StageContext_Deactivate();
    Gfx_FreeDisplayListBuffers();
    main_pool_pop_state('RPLY');
    return picked;
}

void State_ShowdownReplays(void) {
    const SdBattle* boot = Port_ShowdownReplays_BootFile();
    const SdBattle* battle;

    if (boot != NULL) {
        Replay_Play(boot);
        fflush(stderr);
        _Exit(0);
    }
    while ((battle = List_Run()) != NULL) {
        Replay_Play(battle);
    }
    gCurrentGameState = STATE_MENU_SELECT;
}
