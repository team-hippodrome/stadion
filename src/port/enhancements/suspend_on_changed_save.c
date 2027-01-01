// The suspended battle that a changed Game Boy save leaves behind. Compiled with the game code.
//
// When another program changes a linked Game Boy save while the game runs, the game stops at the Transfer Pak error
// screen (src/port/transfer_pak.cpp, Port_GbSaveDisturbed), and the run being played would be lost. Before that
// screen, the game's own suspend data is written, as by the cups' and castle's "Save and quit": the main menu offers
// the run again after a restart, from the start of the battle (the record has no place for a battle's turns).
//
// Only the Stadium Cups and the Gym Leader Castle can be suspended, except for the castle's rival, as in the game.
#include <stdio.h>

#include "global.h"
#include "game_state.h"
#include "session.h"
#include "save_data.h"

#include "StadionPort.h"

#define CASTLE_RIVAL 9 // gSessionContext.modeSelection of the rival battle

typedef enum SuspendPoint {
    SUSPEND_NONE,   // no run, or one that is over
    SUSPEND_BATTLE, // the session's battle is next or being fought
    SUSPEND_WON,    // it was won: the next one is suspended
    SUSPEND_LOST,   // it was lost: suspending spends a continue, as in the loss menu
} SuspendPoint;

static SuspendPoint sPoint;
// the session when the battle ended: the result screen moves these on when the player chooses to continue
static s32 sEndSelection;
static s32 sEndRound;
static s32 sEndContinues;

static s32 Suspend_Possible(void) {
    return ((gSessionContext.mode >= SESSION_MODE_NINTENDO_CUP_97) && (gSessionContext.mode <= SESSION_MODE_PRIME_CUP)) ||
           ((gSessionContext.mode == SESSION_MODE_GYM_LEADER_CASTLE) &&
            ((gSessionContext.modeSelection != CASTLE_RIVAL) || PortEnh_GlcCup()));
}

void Port_SuspendBattleStarts(void) {
    sPoint = Suspend_Possible() ? SUSPEND_BATTLE : SUSPEND_NONE;
}

void Port_SuspendBattleEnds(void) {
    s32 cleared = (gSessionContext.mode == SESSION_MODE_GYM_LEADER_CASTLE) ? PortEnh_GlcRunCleared()
                                                                           : (gSessionContext.roundOrDemoId >= 8);

    if (sPoint == SUSPEND_NONE) {
        return;
    }
    sEndSelection = gSessionContext.modeSelection;
    sEndRound = gSessionContext.roundOrDemoId;
    sEndContinues = gSessionContext.continueCount;
    if (gSessionContext.battleSides[0].wonBattle == 1) {
        sPoint = cleared ? SUSPEND_NONE : SUSPEND_WON;
    } else {
        sPoint = (sEndContinues > 0) ? SUSPEND_LOST : SUSPEND_NONE;
    }
}

void Port_SuspendRunEnds(void) {
    sPoint = SUSPEND_NONE;
}

void Port_SuspendForChangedSave(int port) {
    if (!Port_GbSaveDisturbed(port) || (sPoint == SUSPEND_NONE) || !Save_EnsureBankLoaded(2)) {
        return;
    }
    if ((sPoint == SUSPEND_WON) && (gSessionContext.modeSelection == sEndSelection) &&
        (gSessionContext.roundOrDemoId == sEndRound)) {
        PortEnh_GlcAdvanceRound();
    } else if ((sPoint == SUSPEND_LOST) && (gSessionContext.continueCount == sEndContinues)) {
        gSessionContext.continueCount--;
    }
    sPoint = SUSPEND_NONE;
    Session_SaveContinueData();
    Save_FlushBank(2);
    fprintf(stderr, "[gbpak] run suspended: mode %d, selection %d, battle %d, %d continue(s)\n",
            (int)gSessionContext.mode, (int)gSessionContext.modeSelection, (int)gSessionContext.roundOrDemoId,
            (int)gSessionContext.continueCount);
}
