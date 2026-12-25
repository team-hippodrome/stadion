// Whether a move is physical or special: by its type, or by the move itself (battle_engine_mechanics.c).
#include "rule_answers.h"

// The moves for which the modern category differs from the one of their type, each with a rule of its own
#define CATEGORY(rule, move) { RULE_##rule, RULE_##rule##__SPECIAL, move }

static const struct {
    s32 rule, special, move;
} sMoves[] = {
    CATEGORY(MOVE_HYPER_BEAM_SPLIT_USERS_ACID, ACID),
    CATEGORY(MOVE_HYPER_BEAM_SPLIT_USERS_CLAMP, MOVE_CLAMP),
    CATEGORY(MOVE_HYPER_BEAM_SPLIT_USERS_CRABHAMMER, CRABHAMMER),
    CATEGORY(MOVE_HYPER_BEAM_SPLIT_USERS_FIRE_PUNCH, FIRE_PUNCH),
    CATEGORY(MOVE_HYPER_BEAM_SPLIT_USERS_GUST, GUST),
    CATEGORY(MOVE_HYPER_BEAM_SPLIT_USERS_ICE_PUNCH, ICE_PUNCH),
    CATEGORY(MOVE_HYPER_BEAM_SPLIT_USERS_RAZOR_LEAF, RAZOR_LEAF),
    CATEGORY(MOVE_HYPER_BEAM_SPLIT_USERS_RAZOR_WIND, RAZOR_WIND),
    CATEGORY(MOVE_HYPER_BEAM_SPLIT_USERS_SLUDGE, SLUDGE),
    CATEGORY(MOVE_HYPER_BEAM_SPLIT_USERS_SMOG, SMOG),
    CATEGORY(MOVE_HYPER_BEAM_SPLIT_USERS_SWIFT, SWIFT),
    CATEGORY(MOVE_HYPER_BEAM_SPLIT_USERS_THUNDER_PUNCH, THUNDERPUNCH),
    CATEGORY(MOVE_HYPER_BEAM_SPLIT_USERS_TRI_ATTACK, TRI_ATTACK),
    CATEGORY(MOVE_HYPER_BEAM_SPLIT_USERS_VINE_WHIP, VINE_WHIP),
    CATEGORY(MOVE_HYPER_BEAM_SPLIT_USERS_WATERFALL, WATERFALL),
};

s32 PortRule_MoveIsSpecial(s32 move, s32 type) {
    s32 i;

    if (RULE_IS(TYPE_PHYSICAL_SPECIAL_SPLIT, BY_MOVE)) {
        if (move == BITE) { // physical, whichever type it has
            return FALSE;
        }
        for (i = 0; i < ARRAY_COUNT(sMoves); i++) {
            if (sMoves[i].move == move) {
                return RuleIs(sMoves[i].rule, sMoves[i].special);
            }
        }
    } else if (type == DARK && (RULE_IS(TYPE_NEW_TYPE_CATEGORY, SPECIAL) || RULE_IS(TYPE_NEW_TYPE_CATEGORY, PHYSICAL))) {
        return RULE_IS(TYPE_NEW_TYPE_CATEGORY, SPECIAL);
    }
    return type >= FIRE;
}
