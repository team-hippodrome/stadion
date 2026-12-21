// Analog to digital (hippodrome-utils docs/specs/ANALOG_TO_DIGITAL.md): most of Stadium reads only the D-pad, so the
// stick stands in for it: pushed past the point where the game's own stick menus count it (0x32, MiniGameSelect), it
// holds the D-pad direction it is pushed in, the stronger of its two axes, and lets go once it is back under 40 (so a
// stick resting near the line does not chatter). Held, it repeats the way a held D-pad does (the menus do that
// themselves). Left alone, as the spec says:
// - the Pokémon card's hue picker, where the stick turns the hue and the D-pad steps it by 1° (the card masks out
//   the stick's directions, PortEnh_StickDpad);
// - Ekans' Hoop Hurl, which aims with the D-pad and throws with the stick;
// - the Gallery, whose camera is on the stick.
// Also LZ (LZ_BUTTON.md), a port button: Z for the game, or a screen's own (PortEnh_LZClaim). Compiled with the game
// code.
#include "global.h"
#include "variables.h"
#include "src/controller.h"
#include "StadionPort.h"
#include "enhancements.h"

#include <hippodrome/analog_dpad.h>

#define A2D_PRESS 0x32   // past it the stick holds a direction (the game's own threshold)
#define A2D_RELEASE 40   // under it the stick lets go

static u16 sStickDpad[MAXCONTROLLERS];  // the direction the stick holds (0 or one BTN_D*)
static u16 sStickOnly[MAXCONTROLLERS];  // the part of it the D-pad itself does not hold
static u8 sLZDown[MAXCONTROLLERS];
static u8 sLZPressed[MAXCONTROLLERS];
static hu_input_claims sClaims[MAXCONTROLLERS]; // (LZ's only)
static u8 sLZOwn[MAXCONTROLLERS]; // this press went to the screen that claimed it: not Z until it is released
static s32 sSuspended;
static s32 sGameState;

void PortEnh_A2DGameState(int state) {
    sGameState = state;
}

void PortEnh_A2DSuspend(int on) {
    sSuspended = on;
}

static s32 Active(void) {
    if (sSuspended || !Port_Enh_AnalogToDigitalEnabled()) {
        return 0;
    }
#if !defined(VERSION_JP)
    if (sGameState == STATE_GALLERY) {
        return 0;
    }
#endif
    return 1;
}

// How far the stick is pushed towards `dir`.
static s32 Along(u16 dir, s32 x, s32 y) {
    switch (dir) {
        case BTN_DRIGHT:
            return x;
        case BTN_DLEFT:
            return -x;
        case BTN_DUP:
            return y;
        default:
            return -y;
    }
}

static u16 StickDirection(u16 held, s32 x, s32 y) {
    s32 ax = x < 0 ? -x : x;
    s32 ay = y < 0 ? -y : y;

    if (held != 0) {
        s32 along = Along(held, x, y);
        s32 other = (held & (BTN_DLEFT | BTN_DRIGHT)) ? ay : ax;
        if (along >= A2D_RELEASE && !(other > A2D_PRESS && other > along)) {
            return held; // still pushed that way, and the other axis has not taken over
        }
    }
    if (ax >= ay && ax > A2D_PRESS) {
        return x > 0 ? BTN_DRIGHT : BTN_DLEFT;
    }
    if (ay > ax && ay > A2D_PRESS) {
        return y > 0 ? BTN_DUP : BTN_DDOWN;
    }
    return 0;
}

uint16_t PortEnh_ControllerButtons(int index, uint16_t buttons, int16_t stick_x, int16_t stick_y) {
    u16 dir = 0;
    bool claimed;

    if (index < 0 || index >= MAXCONTROLLERS) {
        return buttons & ~BTN_LZ;
    }
    sLZPressed[index] = (buttons & BTN_LZ) && !sLZDown[index];
    sLZDown[index] = (buttons & BTN_LZ) != 0;
    buttons &= ~BTN_LZ;
    claimed = hu_input_claims_read(&sClaims[index]).lz_claimed;
    if (sLZPressed[index]) {
        sLZOwn[index] = claimed;
    }
    if (sLZDown[index] && !sLZOwn[index]) {
        buttons |= BTN_Z;
    }

    if (Active()) {
        dir = StickDirection(sStickDpad[index], stick_x, stick_y);
    }
    sStickDpad[index] = dir;
    sStickOnly[index] = dir & ~buttons;
    return buttons | dir;
}

uint16_t PortEnh_StickDpad(int index) {
    return (index >= 0 && index < MAXCONTROLLERS) ? sStickOnly[index] : 0;
}

void PortEnh_LZClaim(int index) {
    if (index >= 0 && index < MAXCONTROLLERS) {
        hu_lz_claim(&sClaims[index]);
    }
}

int Port_ContLZ(int index, int pressed) {
    if (index < 0 || index >= MAXCONTROLLERS) {
        return 0;
    }
    return pressed ? sLZPressed[index] : sLZDown[index];
}
