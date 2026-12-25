// Whether a move is physical or special: by its type, or by the move itself (battle_engine_mechanics.c).
#include "rule_answers.h"

// The special ones where each move has its own category. Status moves do no damage and don't matter.
static const u8 sSpecialMoves[] = {
    RAZOR_WIND, GUST, SONICBOOM, ACID, EMBER, FLAMETHROWER, WATER_GUN, HYDRO_PUMP, SURF, ICE_BEAM, BLIZZARD,
    PSYBEAM, BUBBLEBEAM, AURORA_BEAM, HYPER_BEAM, ABSORB, MEGA_DRAIN, SOLARBEAM, PETAL_DANCE, DRAGON_RAGE,
    FIRE_SPIN, THUNDERSHOCK, THUNDERBOLT, THUNDER, CONFUSION, PSYCHIC_M, NIGHT_SHADE, SMOG, SLUDGE, FIRE_BLAST,
    SWIFT, DREAM_EATER, BUBBLE, PSYWAVE, TRI_ATTACK,
};

s32 Rules_SpecialByMove(s32 move) {
    u32 i;

    for (i = 0; i < ARRAY_COUNT(sSpecialMoves); i++) {
        if (sSpecialMoves[i] == move) {
            return TRUE;
        }
    }
    return FALSE;
}

s32 PortRule_MoveIsSpecial(s32 move, s32 type) {
    if (RULE_IS(TYPE_PHYSICAL_SPECIAL_SPLIT, BY_MOVE)) {
        return Rules_SpecialByMove(move);
    }
    if (type == DARK && (RULE_IS(TYPE_NEW_TYPE_CATEGORY, SPECIAL) || RULE_IS(TYPE_NEW_TYPE_CATEGORY, PHYSICAL))) {
        return RULE_IS(TYPE_NEW_TYPE_CATEGORY, SPECIAL);
    }
    return type >= FIRE;
}
