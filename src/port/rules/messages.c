// What the battle says when the games differ in the text only.
#include "rule_answers.h"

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
    return !RULE_IS(RAMPAGE_CONFUSION_MESSAGE, NO_MESSAGE);
}

s32 PortRule_PartnerPikachuSpeaks(void) {
    return !RULE_IS(UI_STARTER_PIKACHU, NO_SPECIAL_TREATMENT);
}
