// Continues in the Gym Leader Castle (hippodrome-utils docs/specs/CONTINUES_IN_GLC.md). Compiled with the game code.
//
// The Stadium Cups give a continue for each battle won without a Pokémon fainting (BattlePrep_IsPerfectCupWin: the
// PERFECT and extra continue labels) and let a lost battle be fought again by spending one (the cup loss menu:
// Continue / Save / Re-enter / From the start / Quit). The castle has neither: BattlePrep_ShowCastleResult only offers
// Re-enter / Re-start at this GYM / Quit after a loss. "On" gives the castle the cups' rules, run by run:
// - a castle battle won without a faint earns a continue (the cups' PERFECT reveal and extra continue label, the
//   latter left out after the last battle of a run: the gym leader, or the rival);
// - after a loss, the cups' loss menu, its fourth row being the castle's Re-start at this GYM: Continue fights the
//   same trainer again, Save spends a continue and suspends the run (not offered against the rival: the game's
//   suspend data has no place for him);
// - "Keep battling?" shows the continues left, as it does in the cups.
// The count lives where the cups keep theirs (gSessionContext.continueCount, kept by the game's suspend data); a run
// is one gym, or the Elite Four and the rival after them: team selection starts a new one (Team_ResetOpponentHistory)
// except for the rival, who is fought with what was left from the Elite Four.
#include <stdio.h>

#include "global.h"
#include "game_state.h"

#include "StadionPort.h"
#include "enhancements.h"

#define GLC_RIVAL 9 // gSessionContext.modeSelection of the rival battle (8: the Elite Four)

int PortEnh_GlcContinuesActive(void) {
    return (gSessionContext.mode == SESSION_MODE_GYM_LEADER_CASTLE) && (Port_Enh_GlcContinues() != PORT_GLC_OFF);
}

int PortEnh_GlcLastBattle(void) {
    if (gSessionContext.modeSelection == GLC_RIVAL) {
        return 1;
    }
    // the gym leader closes a gym's run; Lance (Elite Four 4) is followed by the rival
    return (gSessionContext.modeSelection < 8) && (gSessionContext.roundOrDemoId >= 4);
}

int PortEnh_GlcRivalBattle(void) {
    return PortEnh_GlcContinuesActive() && (gSessionContext.modeSelection == GLC_RIVAL);
}

void PortEnh_GlcRivalTeamSelect(int continues_before) {
    if (gSessionContext.mode == SESSION_MODE_GYM_LEADER_CASTLE && Port_Enh_GlcContinues() != PORT_GLC_OFF) {
        gSessionContext.continueCount = (u8)continues_before;
    }
    if (Port_Enh_Log()) {
        fprintf(stderr, "[glc-continues] rival: %d continue(s)\n", (int)gSessionContext.continueCount);
    }
}
