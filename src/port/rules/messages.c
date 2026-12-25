// What the battle says when the games differ in the text only.
#include "rule_answers.h"
#include "src/text_system.h"
#include "src/graphics_textures.h"
#include "StadionPort.h"

// The effectiveness (5, 10, 20) that the texts go by; 0 is "doesn't affect". games_own: from weaknesses and
// resistances counted together; last_row: the multiplier of the type chart's last matching row.
s32 PortRule_EffectivenessShown(s32 games_own, s32 last_row, s32 immune_row) {
    Rules_TypesChecked(immune_row);
    if (immune_row) {
        if (RULE_IS(TYPE_IMMUNE_TEXT_DUAL, ALWAYS_DOESNT_AFFECT)) {
            return 0;
        }
        return RULE_IS(TYPE_IMMUNE_TEXT_DUAL, DOESNT_AFFECT_ONLY_IF_THE_IMMUNITY) ? last_row : games_own;
    }
    return RULE_IS(TYPE_EFFECTIVENESS_MESSAGE, ONLY_THE_LAST_MATCHING_CHART_ROW) ? last_row : games_own;
}

s32 PortRule_FailedMirrorMoveIsUnannounced(void) {
    return !RULE_IS(UI_JP_MIRROR_MOVE_BUFFER, NOT_REMOVED);
}

s32 PortRule_SelfHitNamesMetronomesMove(void) {
    return !RULE_IS(UI_METRONOME_CONFUSION_NAME, NO_MOVE_IS_NAMED);
}

s32 PortRule_RampageTellsOfConfusion(void) {
    return !RULE_IS(RAMPAGE_CONFUSION_MESSAGE, NO_MESSAGE) && !Rules_RampageKeepsConfusion(sBattleUser);
}

s32 PortRule_PartnerPikachuSpeaks(void) {
    return !RULE_IS(UI_STARTER_PIKACHU, NO_SPECIAL_TREATMENT);
}

// ---- why an attack failed ----

static s32 sRolledTheMost; // the accuracy roll was 255

static char* Nickname(s32 side) {
    return (char*) Battle_GetActiveMonNickname(sActivePokemon[side]);
}

// before an accuracy check
void PortRule_AccuracyCheckBegins(void) {
    if (!RULE_IS(MSG_EVADE_STALE_FLAG, YES_AFTER_A_STATUS_MOVE_MISSED)) {
        sRolledTheMost = FALSE;
    }
}

void PortRule_AccuracyRolled(s32 roll) {
    sRolledTheMost |= roll == 0xFF;
}

// after the text of a failed attack is queued. missed: it is the text of a miss
void PortRule_FailureText(s32 missed) {
    s32 target = !sBattleScene.scene->actingSide;

    if (!missed) {
        return;
    }
    if (Rules_SaysNoScratch()) {
        sBattleMessageQueues->buffer[1][0] = 0;
        strncpy((char*) &sBattleMessageQueues->buffer[1][1], Port_TextPortString("PORT_NO_SCRATCH"), 0x3E);
        sBattleMessageQueues->buffer[1][0x3F] = 0;
    } else if (sRolledTheMost && RULE_IS(MSG_EVADE_TEXT_1_256, YES_EVADED_THE_ATTACK)) {
        BATTLE_SET_MESSAGE_TOKEN(0x19, Nickname(target));
        BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], -0x3D, Nickname(target));
        sRolledTheMost = FALSE;
    }
}

// after the text of a Leech Seed that did not work is queued
void PortRule_LeechSeedFailureText(void) {
    s32 user = sBattleScene.scene->actingSide;

    if (RULE_IS(MSG_LEECH_SEED_FAILURE, BUT_IT_FAILED_FOR_EVERY_REASON)) {
        BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x42);
    } else if (RULE_IS(MSG_LEECH_SEED_FAILURE, DIFFERENT_TEXTS_FOR_A_MISS_GRASS)) {
        if (sBattleTarget->types[0] == GRASS || sBattleTarget->types[1] == GRASS) {
            BATTLE_SET_MESSAGE_TOKEN(0x19, Nickname(!user));
            BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], 0x1B, Nickname(!user));
        } else if (sBattleTarget->volatileStatusFlags & (VOLATILE_STATUS_LEECH_SEED | VOLATILE_STATUS_SUBSTITUTE)) {
            BATTLE_QUEUE_MESSAGE0(sBattleMessageQueues->buffer[1], -0x42);
        } else {
            BATTLE_SET_MESSAGE_TOKEN(0x19, Nickname(user));
            BATTLE_QUEUE_MESSAGE1(sBattleMessageQueues->buffer[1], 0x1A, Nickname(user));
        }
    }
}

// ---- a Substitute breaks ----

// The text for breaking stands where the text for the hit stood. side: of the Substitute
void PortRule_SubstituteBrokeAfterHit(s32 side, s32 self_hit, s32 effectiveness) {
    s8* broke = sBattleMessageQueues->buffer[7];
    s8 hit[64];
    s8* line = NULL;

    if (!RULE_IS(UI_SUB_TOOK_DAMAGE_TEXT, YES_FOLLOWED_BY_THE_TEXT)) {
        return;
    }
    BATTLE_SET_MESSAGE_TOKEN(0x19, Nickname(side));
    BATTLE_QUEUE_MESSAGE1(hit, 0x2B, Nickname(side));
    // a line of the box that nothing else of this hit will use
    if (!self_hit && (effectiveness & 0x7F) == 10) {
        line = sBattleMessageQueues->buffer[1];
    } else if (self_hit || sBattleCritFlag == 0) {
        line = sBattleMessageQueues->buffer[4];
    }
    if (line != NULL) {
        bcopy(hit, line, sizeof(hit));
    } else {
        strcpy((char*) &broke[1], "The hit broke the SUBSTITUTE!");
    }
}

// ---- the move menu ----

static s32 IsDisabled(const BattleMonRuntime* mon, s32 slot) {
    return (mon->disabledMoveState & 0xF) && slot == mon->disabledMoveState >> 4;
}

// whether this slot shows a word in the place of its type and PP
s32 PortRule_MoveLabelReplaced(const BattleMonRuntime* mon, s32 slot) {
    return RULE_IS(MSG_DISABLED_MOVE_MENU, DISABLED_REPLACES_ITS_TYPE_AND_PP) && IsDisabled(mon, slot);
}

// sets the color of a slot's move name, where a disabled one stands out
void PortRule_TintDisabledMove(const BattleMonRuntime* mon, s32 slot) {
    if (RULE_IS(MSG_DISABLED_MOVE_MENU, GRAYED_OUT) && IsDisabled(mon, slot)) {
        Gfx_SetEnvColor(0x70, 0x70, 0x70, 0xFF);
    }
}

// whether choosing a disabled move prints nothing, as it cannot be selected
s32 PortRule_DisabledMoveIsGray(void) {
    return RULE_IS(MSG_DISABLED_MOVE_MENU, GRAYED_OUT);
}

// x, y: of the move menu
void PortRule_DrawDisabledLabel(const BattleMonRuntime* mon, s32 x, s32 y) {
    static const s16 kLeft[4] = { 40, 124, 110, 26 };
    static const s16 kTop[4] = { 14, 27, 47, 34 };
    s32 i;

    for (i = 0; i < 4; i++) {
        if (PortRule_MoveLabelReplaced(mon, i)) {
            Font_Printf(x + kLeft[i], y + kTop[i], "Disabled");
        }
    }
}

// ---- HP of the computer's Pokemon ----

static s32 ShownAsOpponent(const ActivePokemon* pokemon) {
    return (pokemon->teamRoster->isHuman & 2) != 0;
}

s32 PortRule_HpNumberHidden(const ActivePokemon* pokemon) {
    return ShownAsOpponent(pokemon) &&
           (RULE_IS(UI_HP_DISPLAY, ONLY_A_BAR_FOR_THE_OPPONENT) || RULE_IS(UI_HP_DISPLAY, A_PERCENTAGE_FOR_THE_OPPONENT));
}

// in the status box, whose text is being drawn
void PortRule_DrawHpPercentage(const ActivePokemon* pokemon, s32 hp, s32 max_hp, s32 x, s32 y) {
    s32 percent;

    if (!ShownAsOpponent(pokemon) || !RULE_IS(UI_HP_DISPLAY, A_PERCENTAGE_FOR_THE_OPPONENT) || max_hp == 0) {
        return;
    }
    percent = (hp * 100 + max_hp - 1) / max_hp;
    if (percent == 100 && hp < max_hp) {
        percent = 99;
    }
    Font_SetActive(1, 0);
    Gfx_SetEnvColor(0xFF, 0xFF, 0xFF, 0xFF);
    Font_Printf(x + 24, y + 29, "%d%%", percent);
}

// ---- a status from an attack's side effect shakes something ----

#define SHAKE_FRAMES 30

extern void BattleScene_StartCameraShake(ActivePokemon* active_pokemon);

static s32 sShake; // frames left of the opponent's box

// side: of the Pokemon that got the status
void PortRule_SideEffectStatus(s32 side) {
    if (RULE_IS(UI_SIDE_STATUS_SHAKE_PLAYER, NEITHER_SIDE_SHAKES)) {
        return;
    }
    if (side == 1) {
        sShake = SHAKE_FRAMES;
    } else if (RULE_IS(UI_SIDE_STATUS_SHAKE_PLAYER, YES_THE_SCREEN_SHAKES)) {
        BattleScene_StartCameraShake(sActivePokemon[side]);
    } else if (RULE_IS(UI_SIDE_STATUS_SHAKE_PLAYER, NO_ONLY_THE_OPPONENTS_SIDE_HAS)) {
        return; // the player's side only reads about it
    }
}

// how far a side's status box stands to the right in this frame
s32 PortRule_HudShake(s32 side) {
    if (side != 1 || sShake == 0) {
        return 0;
    }
    sShake--;
    return sShake & 2 ? 3 : -3;
}
